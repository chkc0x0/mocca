#include "TestSupport.h"
#include "core/Logger.h"
#include "text/FontCoverage.h"
#include "text/FontRegistry.h"
#include "text/TextLayout.h"
#include "text/TextLayoutBuilder.h"
#include "text/TextShaper.h"
#include <algorithm>
#include <atomic>
#include <barrier>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#ifndef mc_testFont
#	define mc_testFont ""
#endif

namespace mtest
{
	using mocca::mtext::FontDescriptorOverrides;
	using mocca::mtext::TextLayoutStyle;
	using namespace mocca::mtext::detail;

	class ThreadSafetyTest : public AppTest
	{
	protected:
		void SetUp() override
		{
			AppTest::SetUp();
			if (mc_testFont[0] == '\0')
			{
				GTEST_SKIP() << "test font path was not defined at build time";
			}

			App().Fonts().RegisterFile(
				mc_testFont,
				FontDescriptorOverrides{.Family = "Test"}
			);

			TextShaper::PurgeCache();
			TextLayoutBuilder::PurgeCache();
		}

		static auto Style(float size = 16.0F) -> TextLayoutStyle
		{
			TextLayoutStyle out;
			out.Families = {"Test"};
			out.SizePx = size;
			return out;
		}

		static auto Corpus() -> const std::vector<std::string>&
		{
			static const std::vector<std::string> Texts = {
				"Hello",
				"Hello, world",
				"The quick brown fox jumps over the lazy dog",
				"Lorem ipsum dolor sit amet, consectetur adipiscing elit",
				"mocca",
				"A",
				" ",
				"tab\there",
				"0123456789",
				"multi\nline\ntext",
			};
			return Texts;
		}

		static auto TotalAdvance(const ShapedText& shaped) -> int64_t
		{
			int64_t sum = 0;
			for (const auto& item : shaped.Items)
			{
				for (const auto& glyph : item.Glyphs)
				{
					sum += glyph.XAdvance;
				}
			}
			return sum;
		}

		template <class F> static void Parallel(size_t count, F body)
		{
			std::barrier start{static_cast<std::ptrdiff_t>(count + 1)};
			std::vector<std::thread> workers;
			workers.reserve(count);

			for (size_t i = 0; i < count; ++i)
			{
				workers.emplace_back(
					[&, i]() -> void
					{
						start.arrive_and_wait();
						body(i);
					}
				);
			}

			start.arrive_and_wait();
			for (auto& worker : workers)
			{
				worker.join();
			}
		}
	};

	TEST_F(ThreadSafetyTest, ShapeManyThreadsEqualsSingleThread)
	{
		TextShaper::PurgeCache();
		std::vector<int64_t> expected;
		for (const auto& text : Corpus())
		{
			auto shaped = TextShaper::Shape(text, Style());
			ASSERT_NE(shaped, nullptr);
			expected.push_back(TotalAdvance(*shaped));
		}

		TextShaper::PurgeCache();

		constexpr size_t Threads = 8;
		constexpr int Rounds = 40;
		std::vector<std::string> failures;
		std::mutex failureMutex;

		Parallel(
			Threads,
			[&](size_t) -> void
			{
				for (int round = 0; round < Rounds; ++round)
				{
					for (size_t i = 0; i < Corpus().size(); ++i)
					{
						auto shaped = TextShaper::Shape(Corpus()[i], Style());
						if (shaped == nullptr)
						{
							std::string failure = "null result";
							std::scoped_lock lock{failureMutex};
							failures.push_back(failure);
							continue;
						}

						if (int64_t got = TotalAdvance(*shaped);
							got != expected[i])
						{
							std::string failure = "advance mismatch for '" +
												  Corpus()[i] +
												  "': " + std::to_string(got);
							std::scoped_lock lock{failureMutex};
							failures.push_back(failure);
						}
					}
				}
			}
		);

		EXPECT_TRUE(failures.empty()) << failures.front();
	}

	TEST_F(ThreadSafetyTest, ShapedIdsUniqueAcrossThreads)
	{
		TextShaper::PurgeCache();

		constexpr size_t Threads = 8;
		constexpr int Rounds = 24;
		std::vector<uint64_t> ids;
		std::mutex idMutex;

		Parallel(
			Threads,
			[&](size_t worker) -> void
			{
				for (int round = 0; round < Rounds; ++round)
				{
					auto text = "w" + std::to_string(worker) + "r" +
								std::to_string(round);
					auto shaped = TextShaper::Shape(text, Style());
					if (shaped == nullptr)
					{
						continue;
					}

					std::scoped_lock lock{idMutex};
					ids.push_back(shaped->Id);
				}
			}
		);

		ASSERT_FALSE(ids.empty());
		std::ranges::sort(ids);
		auto dup = std::ranges::adjacent_find(ids);
		EXPECT_EQ(dup, ids.end()) << "duplicate shaped id " << *dup;

		for (size_t i = 1; i < ids.size(); ++i)
		{
			ASSERT_EQ(ids[i], ids[i - 1] + 1);
		}
	}

	TEST_F(ThreadSafetyTest, LayoutManyThreadsEqualSingleThread)
	{
		TextShaper::PurgeCache();
		TextLayoutBuilder::PurgeCache();

		std::vector<std::shared_ptr<const ShapedText>> shaped;
		std::vector<float> expected;
		for (const auto& text : Corpus())
		{
			shaped.push_back(TextShaper::Shape(text, Style()));
			ASSERT_NE(shaped.back(), nullptr);
			auto layout = TextLayoutBuilder::LayoutFor(
				shaped.back(),
				Style(),
				120.0F,
				true
			);
			ASSERT_NE(layout, nullptr);
			expected.push_back(layout->Size.Y);
		}

		TextLayoutBuilder::PurgeCache();

		constexpr size_t Threads = 8;
		constexpr int Rounds = 30;
		std::vector<std::string> failures;
		std::mutex failureMutex;

		Parallel(
			Threads,
			[&](size_t) -> void
			{
				for (int round = 0; round < Rounds; ++round)
				{
					for (size_t i = 0; i < shaped.size(); ++i)
					{
						auto layout = TextLayoutBuilder::LayoutFor(
							shaped[i],
							Style(),
							120.0F,
							true
						);
						if (layout == nullptr || layout->Size.Y != expected[i])
						{
							std::string failure = "width mismatch at " +
												  std::to_string(i);
							std::scoped_lock lock{failureMutex};
							failures.push_back(failure);
						}
					}
				}
			}
		);

		EXPECT_TRUE(failures.empty()) << failures.front();
	}

	TEST_F(ThreadSafetyTest, PurgeWhileShapingStaysCorrect)
	{
		TextShaper::PurgeCache();
		auto reference = TextShaper::Shape("Hello", Style());
		ASSERT_NE(reference, nullptr);
		int64_t expected = TotalAdvance(*reference);

		constexpr size_t Threads = 4;
		constexpr int Rounds = 60;
		std::atomic<int> mismatches{0};
		std::atomic<bool> done{false};

		Parallel(
			Threads,
			[&](size_t) -> void
			{
				for (int round = 0; round < Rounds; ++round)
				{
					auto shaped = TextShaper::Shape("Hello", Style());
					if (shaped == nullptr || TotalAdvance(*shaped) != expected)
					{
						mismatches.fetch_add(1);
					}
				}
				done.store(true, std::memory_order_release);
			}
		);

		EXPECT_EQ(mismatches.load(), 0);
		EXPECT_TRUE(done.load());
	}

	TEST_F(ThreadSafetyTest, FaceLookupStableAcrossThreads)
	{
		::hb_face_t* reference = App().Fonts().Face(0);
		ASSERT_NE(reference, nullptr);

		constexpr size_t Threads = 8;
		std::atomic<int> mismatches{0};

		Parallel(
			Threads,
			[&](size_t) -> void
			{
				for (int i = 0; i < 200; ++i)
				{
					if (App().Fonts().Face(0) != reference)
					{
						mismatches.fetch_add(1);
					}
				}
			}
		);

		EXPECT_EQ(mismatches.load(), 0);
	}

	TEST_F(ThreadSafetyTest, CoverageAnswersConsistently)
	{
		ASSERT_TRUE(FontCoverage::Covers(0, 'A'));
		ASSERT_FALSE(FontCoverage::Covers(0, 0x10FFFF));

		constexpr size_t Threads = 8;
		std::atomic<int> mismatches{0};

		Parallel(
			Threads,
			[&](size_t) -> void
			{
				for (int i = 0; i < 300; ++i)
				{
					if (!FontCoverage::Covers(0, 'A') ||
						FontCoverage::Covers(0, 0x10FFFF))
					{
						mismatches.fetch_add(1);
					}
				}
			}
		);

		EXPECT_EQ(mismatches.load(), 0);
	}

	TEST_F(ThreadSafetyTest, LoggerCallsFromWorkers)
	{
		std::mutex logMutex;
		int calls = 0;
		mocca::Logger::SetLogCallback(
			[&](const mocca::LogMessage&, void*) -> void
			{
				std::scoped_lock lock{logMutex};
				calls++;
			}
		);

		constexpr size_t Threads = 8;
		constexpr int PerThread = 250;

		Parallel(
			Threads,
			[&](size_t worker) -> void
			{
				for (int i = 0; i < PerThread; ++i)
				{
					mc_info("worker {} says {}", worker, i);
				}
			}
		);

		{
			std::scoped_lock lock{logMutex};
			EXPECT_EQ(calls, static_cast<int>(Threads) * PerThread);
		}

		std::atomic<int> nested{0};
		mocca::Logger::SetLogCallback(
			[&](const mocca::LogMessage&, void*) -> void
			{
				if (nested.fetch_add(1, std::memory_order_acq_rel) == 0)
				{
					mc_info("nested log from inside the callback");
				}
			}
		);

		mc_info("outer");
		EXPECT_EQ(nested.load(), 2);

		mocca::Logger::SetLogCallback(nullptr);
	}
}
