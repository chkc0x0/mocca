#include "text/TextPreflight.h"
#include "core/Application.h"
#include "core/Identifiers.h"
#include "core/Logger.h"
#include "core/async/ThreadPool.h"
#include "style/ComputedStyle.h"
#include "style/StyleProperty.h"
#include "text/FontRegistry.h"
#include "text/TextShaper.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <unordered_map>
#include <utility>

namespace mocca::mtext::detail
{
	constexpr double FixedCostNanos = 1500.0;
	constexpr double PerByteNanos = 700.0;

	constexpr double InlineFloorNanos = 60.0e3;

	constexpr double BucketNanos = 350.0e3;
	constexpr size_t BucketMaxRuns = 48;

	constexpr auto StallCap = std::chrono::milliseconds(8);

	constexpr size_t ShapeMapCapacity = 8192;

	auto stampOf(std::string_view content, const styles::ComputedStyle& style)
		-> uint64_t
	{
		using P = styles::StyleProperty;

		auto bits = [](float value) -> size_t
		{ return std::bit_cast<uint32_t>(value); };

		size_t hash = std::hash<std::string_view>{}(content);
		auto mix = [&hash](size_t value) -> void
		{ mocca::detail::hashCombine(hash, value); };

		mix(std::hash<uint32_t>{}(style.Get<P::FontFamily>()));
		mix(bits(style.Get<P::FontSize>().Value));
		mix(bits(style.Get<P::FontWeight>()));
		mix(bits(style.Get<P::FontStretch>()));

		const auto& fontStyle = style.Get<P::FontStyle>();
		mix(std::hash<uint8_t>{}(static_cast<uint8_t>(fontStyle.Style)));
		mix(bits(fontStyle.Angle));

		mix(std::hash<uint32_t>{}(style.Get<P::FontVariationSettings>()));
		mix(std::hash<uint32_t>{}(style.Get<P::FontFeatureSettings>()));
		mix(std::hash<uint8_t>{}(
			static_cast<uint8_t>(style.Get<P::LayoutDirection>())
		));

		auto mixSpacing = [&mix, &bits](
							  const styles::EnumValue<styles::Length>& value
						  ) -> void
		{
			mix(std::hash<size_t>{}(value.index()));
			if (const auto* length = std::get_if<styles::Length>(&value))
			{
				mix(bits(length->Value));
			}
			else if (const auto* keyword = std::get_if<uint8_t>(&value))
			{
				mix(std::hash<uint8_t>{}(*keyword));
			}
		};

		auto mixLineHeight =
			[&mix, &bits](const styles::LineHeightType& value) -> void
		{
			mix(std::hash<size_t>{}(value.index()));
			if (const auto* length = std::get_if<styles::Length>(&value))
			{
				mix(bits(length->Value));
			}
			else if (const auto* number = std::get_if<float>(&value))
			{
				mix(bits(*number));
			}
			else if (const auto* keyword = std::get_if<uint8_t>(&value))
			{
				mix(std::hash<uint8_t>{}(*keyword));
			}
		};

		mixSpacing(style.Get<P::LetterSpacing>());
		mixSpacing(style.Get<P::WordSpacing>());
		mixLineHeight(style.Get<P::LineHeight>());

		if (Application::main != nullptr)
		{
			mix(Application::main->Fonts().Generation());
		}

		return hash;
	}

	auto estimatedNanos(const std::vector<PreflightRun>& runs) -> double
	{
		double total = 0.0;
		for (const auto& run : runs)
		{
			total += FixedCostNanos +
					 (PerByteNanos * static_cast<double>(run.Content.size()));
		}
		return total;
	}

	void shapeInline(const std::vector<PreflightRun>& runs)
	{
		for (const auto& run : runs)
		{
			auto shaped = TextShaper::Shape(run.Content, run.Style);
			if (shaped)
			{
				TextPreflight::Store(run.Stamp, std::move(shaped));
			}
		}
	}

	struct Batch
	{
		std::mutex Mutex;
		std::condition_variable Done;
		size_t Remaining = 0;
	};

	struct Releaser
	{
		Batch* Owner = nullptr;

		~Releaser()
		{
			if (Owner == nullptr)
			{
				return;
			}

			std::scoped_lock lock{Owner->Mutex};
			if (--Owner->Remaining == 0)
			{
				Owner->Done.notify_all();
			}
		}

		Releaser(const Releaser&) = delete;
		auto operator=(const Releaser&) -> Releaser& = delete;
		Releaser() = default;
	};

	struct Counters
	{
		std::atomic<uint64_t> Runs{0};
		std::atomic<uint64_t> Skipped{0};
		std::atomic<uint64_t> Jobs{0};
		std::atomic<uint64_t> InlineRuns{0};
		std::atomic<uint64_t> BlockedFrames{0};
		std::atomic<uint64_t> BlockedNanos{0};
		std::atomic<uint64_t> Timeouts{0};
		std::atomic<uint64_t> Rescues{0};
	};

	auto counters() -> Counters&
	{
		static Counters instance;
		return instance;
	}

	struct ShapeMap
	{
		std::mutex Mutex;
		std::unordered_map<uint64_t, std::shared_ptr<const ShapedText>> Map;

		void Insert(uint64_t stamp, std::shared_ptr<const ShapedText> value)
		{
			if (value == nullptr)
			{
				return;
			}

			std::scoped_lock lock{Mutex};
			if (Map.size() >= ShapeMapCapacity)
			{
				Map.clear();
			}
			Map.emplace(stamp, std::move(value));
		}

		auto Find(uint64_t stamp) -> std::shared_ptr<const ShapedText>
		{
			std::scoped_lock lock{Mutex};
			auto it = Map.find(stamp);
			return it == Map.end() ? nullptr : it->second;
		}
	};

	auto shapes() -> ShapeMap&
	{
		static ShapeMap instance;
		return instance;
	}

	auto TextPreflight::Stamp(
		std::string_view content,
		const styles::ComputedStyle& style
	) -> uint64_t
	{
		return stampOf(content, style);
	}

	void TextPreflight::Store(
		uint64_t stamp,
		std::shared_ptr<const ShapedText> shaped
	)
	{
		shapes().Insert(stamp, std::move(shaped));
	}

	auto TextPreflight::Known(uint64_t stamp) -> bool
	{
		auto& c = counters();
		if (shapes().Find(stamp) != nullptr)
		{
			c.Skipped.fetch_add(1, std::memory_order_relaxed);
			return true;
		}
		return false;
	}

	auto TextPreflight::Take(uint64_t stamp)
		-> std::shared_ptr<const ShapedText>
	{
		auto shaped = shapes().Find(stamp);
		if (shaped != nullptr)
		{
			counters().Rescues.fetch_add(1, std::memory_order_relaxed);
		}
		return shaped;
	}

	void TextPreflight::Run(std::vector<PreflightRun> runs)
	{
		if (runs.empty())
		{
			return;
		}

		auto& c = counters();
		c.Runs.fetch_add(runs.size(), std::memory_order_relaxed);

		double estimate = estimatedNanos(runs);
		auto* pool = async::defaultPool();

		if (pool == nullptr || pool->Inline() || estimate < InlineFloorNanos ||
			runs.size() < 2)
		{
			c.InlineRuns.fetch_add(1, std::memory_order_relaxed);
			shapeInline(runs);
			return;
		}

		std::vector<std::pair<size_t, size_t>> buckets;
		size_t begin = 0;
		double packed = 0.0;
		for (size_t i = 0; i < runs.size(); i++)
		{
			packed += FixedCostNanos +
					  (PerByteNanos *
					   static_cast<double>(runs[i].Content.size()));
			if (packed >= BucketNanos || i + 1 - begin >= BucketMaxRuns)
			{
				buckets.emplace_back(begin, i + 1);
				begin = i + 1;
				packed = 0.0;
			}
		}
		if (begin < runs.size())
		{
			buckets.emplace_back(begin, runs.size());
		}

		auto owned = std::make_shared<std::vector<PreflightRun>>(
			std::move(runs)
		);

		auto batch = std::make_shared<Batch>();
		batch->Remaining = buckets.size();

		for (auto& [from, to] : buckets)
		{
			auto job = pool->Submit(
				async::ThreadPool::Lane::Frame,
				[owned, from, to, batch](const async::CancelToken&) -> bool
				{
					Releaser release;
					release.Owner = batch.get();

					try
					{
						for (size_t i = from; i < to; i++)
						{
							const auto& run = (*owned)[i];
							auto shaped =
								TextShaper::Shape(run.Content, run.Style);
							TextPreflight::Store(run.Stamp, std::move(shaped));
						}
					}
					catch (std::exception& e)
					{
						mc_error(
							ErrorCode::InvalidState,
							"text preflight job threw: {}",
							e.what()
						);
					}
					catch (...)
					{
						mc_error(
							ErrorCode::InvalidState,
							"text preflight job threw"
						);
					}

					return true;
				}
			);
			(void)job;
		}

		c.Jobs.fetch_add(buckets.size(), std::memory_order_relaxed);
		c.BlockedFrames.fetch_add(1, std::memory_order_relaxed);

		auto started = std::chrono::steady_clock::now();
		bool drained = false;
		{
			std::unique_lock lock{batch->Mutex};
			drained = batch->Done.wait_until(
				lock,
				started + StallCap,
				[&batch]() -> bool { return batch->Remaining == 0; }
			);
		}

		auto waited = std::chrono::duration_cast<std::chrono::nanoseconds>(
			std::chrono::steady_clock::now() - started
		);
		c.BlockedNanos.fetch_add(
			static_cast<uint64_t>(waited.count()),
			std::memory_order_relaxed
		);

		if (!drained)
		{
			c.Timeouts.fetch_add(1, std::memory_order_relaxed);
		}
	}

	void TextPreflight::Reset()
	{
		auto& map = shapes();
		std::scoped_lock lock{map.Mutex};
		map.Map.clear();
	}

	auto TextPreflight::Stats() -> PreflightStats
	{
		auto& c = counters();
		return PreflightStats{
			.Runs = c.Runs.load(std::memory_order_relaxed),
			.Skipped = c.Skipped.load(std::memory_order_relaxed),
			.Jobs = c.Jobs.load(std::memory_order_relaxed),
			.InlineRuns = c.InlineRuns.load(std::memory_order_relaxed),
			.BlockedFrames = c.BlockedFrames.load(std::memory_order_relaxed),
			.BlockedNanos = c.BlockedNanos.load(std::memory_order_relaxed),
			.Timeouts = c.Timeouts.load(std::memory_order_relaxed),
			.Rescues = c.Rescues.load(std::memory_order_relaxed),
		};
	}

	void TextPreflight::ResetStats()
	{
		auto& c = counters();
		c.Runs.store(0, std::memory_order_relaxed);
		c.Skipped.store(0, std::memory_order_relaxed);
		c.Jobs.store(0, std::memory_order_relaxed);
		c.InlineRuns.store(0, std::memory_order_relaxed);
		c.BlockedFrames.store(0, std::memory_order_relaxed);
		c.BlockedNanos.store(0, std::memory_order_relaxed);
		c.Timeouts.store(0, std::memory_order_relaxed);
		c.Rescues.store(0, std::memory_order_relaxed);
	}
}
