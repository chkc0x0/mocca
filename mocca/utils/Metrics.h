#pragma once
#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>

namespace mocca::detail
{
	class Metrics
	{
	public:
		enum class Stage : uint8_t
		{
			TextShape,
			TextLayout,
			ImageDecode,
			FontLoad,
			Count,
		};

		struct Sample
		{
			uint64_t Nanos = 0;
			uint64_t Calls = 0;
		};

		struct Snapshot
		{
			std::array<Sample, static_cast<size_t>(Stage::Count)> Stages;

			[[nodiscard]] auto operator[](Stage s) const -> const Sample&
			{
				return Stages[static_cast<size_t>(s)];
			}
		};

		static auto Now() -> Snapshot
		{
			Snapshot snap;
			for (size_t i = 0; i < snap.Stages.size(); ++i)
			{
				const auto& counter = Counters()[i];
				snap.Stages[i].Nanos = counter.Nanos.load(
					std::memory_order_relaxed
				);
				snap.Stages[i].Calls = counter.Calls.load(
					std::memory_order_relaxed
				);
			}
			return snap;
		}

		static auto Delta(const Snapshot& before) -> Snapshot
		{
			auto after = Now();
			for (size_t i = 0; i < after.Stages.size(); ++i)
			{
				after.Stages[i].Nanos -= before.Stages[i].Nanos;
				after.Stages[i].Calls -= before.Stages[i].Calls;
			}
			return after;
		}

		static void Add(Stage stage, uint64_t nanos)
		{
			auto& counter = Counters()[static_cast<size_t>(stage)];
			counter.Nanos.fetch_add(nanos, std::memory_order_relaxed);
			counter.Calls.fetch_add(1, std::memory_order_relaxed);
		}

		static void Reset()
		{
			for (auto& counter : Counters())
			{
				counter.Nanos.store(0, std::memory_order_relaxed);
				counter.Calls.store(0, std::memory_order_relaxed);
			}
		}

		[[nodiscard]] static auto Millis(const Sample& s) -> double
		{
			return static_cast<double>(s.Nanos) / 1.0e6;
		}

		class Scoped
		{
		public:
			explicit Scoped(Stage stage)
				: _stage(stage), _start(std::chrono::steady_clock::now())
			{
			}

			~Scoped()
			{
				auto delta = std::chrono::steady_clock::now() - _start;
				Add(_stage,
					static_cast<uint64_t>(
						std::chrono::duration_cast<std::chrono::nanoseconds>(
							delta
						)
							.count()
					));
			}

			Scoped(const Scoped&) = delete;
			auto operator=(const Scoped&) -> Scoped& = delete;
			Scoped(Scoped&&) = delete;
			auto operator=(Scoped&&) -> Scoped& = delete;

		private:
			Stage _stage;
			std::chrono::steady_clock::time_point _start;
		};

	private:
		struct StageCounters
		{
			std::atomic<uint64_t> Nanos{0};
			std::atomic<uint64_t> Calls{0};
		};

		static auto Counters()
			-> std::array<StageCounters, static_cast<size_t>(Stage::Count)>&
		{
			static std::array<StageCounters, static_cast<size_t>(Stage::Count)>
				counters;
			return counters;
		}
	};
}
