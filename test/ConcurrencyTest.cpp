#include "TestSupport.h"
#include "core/async/ThreadPool.h"
#include "utils/ThreadGuard.h"
#include <atomic>
#include <chrono>
#include <exception>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace mtest
{
	using Pool = mocca::async::ThreadPool;
	using mocca::async::CancelToken;
	using mocca::async::PoolOptions;

	template <class P>
	auto pumpUntilSettled(P& promise, int spins = 4000) -> bool
	{
		for (int i = 0; i < spins; ++i)
		{
			mocca::async::drainMainThread();
			if (!promise.Pending())
			{
				mocca::async::drainMainThread();
				return true;
			}

			std::this_thread::sleep_for(std::chrono::milliseconds(1));
		}

		mocca::async::drainMainThread();
		return !promise.Pending();
	}

	using ConcurrencyTest = AppTest;

	TEST_F(ConcurrencyTest, PoolRunsEveryJobAndSettles)
	{
		Pool pool(4);
		EXPECT_EQ(pool.Size(), 4U);
		EXPECT_FALSE(pool.Inline());

		std::atomic<int> hits{0};
		std::vector<mocca::Promise<int>> jobs;
		jobs.reserve(32);

		for (int i = 0; i < 32; ++i)
		{
			jobs.push_back(pool.Submit(
				[&hits, i](const CancelToken&) -> int
				{
					hits.fetch_add(1, std::memory_order_relaxed);
					return i * 2;
				}
			));
		}

		std::optional<std::size_t> count;
		std::optional<int> sum;
		auto all = mocca::Promise<int>::All(
			std::span<const mocca::Promise<int>>{jobs}
		);

		all.Then(
			   [&count](const std::vector<int>& values) -> int
			   {
				   count = values.size();
				   int total = 0;
				   for (auto v : values)
				   {
					   total += v;
				   }
				   return total;
			   }
		)
			.Then(
				[&sum](int total) -> int
				{
					sum = total;
					return total;
				}
			);

		ASSERT_TRUE(pumpUntilSettled(all));
		EXPECT_EQ(hits.load(), 32);
		ASSERT_TRUE(count.has_value());
		EXPECT_EQ(*count, 32U);
		ASSERT_TRUE(sum.has_value());

		EXPECT_EQ(*sum, 2 * (31 * 32 / 2));
		EXPECT_EQ(pool.Queued(), 0U);
	}

	TEST_F(ConcurrencyTest, InlinePoolIsDefaultBehaviour)
	{
		Pool pool(0);
		EXPECT_EQ(pool.Size(), 0U);
		EXPECT_TRUE(pool.Inline());

		bool ran = false;
		bool onUi = false;
		auto p = pool.Submit(
			[&ran, &onUi](const CancelToken&) -> int
			{
				ran = true;
				onUi = mocca::detail::ThreadGuard::IsUiThread();
				return 5;
			}
		);

		EXPECT_TRUE(ran);
		EXPECT_TRUE(onUi);
		EXPECT_FALSE(p.Pending());
		ASSERT_NE(p.TryValue(), nullptr);
		EXPECT_EQ(*p.TryValue(), 5);
	}

	TEST_F(ConcurrencyTest, MailboxOrder)
	{
		std::vector<int> order;

		for (int i = 0; i < 3; ++i)
		{
			mocca::async::postToMain(
				[&order, i]() -> void { order.push_back(i); }
			);
		}

		for (int i = 10; i < 13; ++i)
		{
			mocca::async::queueMicrotask(
				[&order, i]() -> void { order.push_back(i); }
			);
		}

		mocca::async::drainMainThread();

		EXPECT_EQ(order, (std::vector<int>{0, 1, 2, 10, 11, 12}));
	}

	TEST_F(ConcurrencyTest, ThenRunsOnUiThread)
	{
		Pool pool(2);
		std::atomic<bool> bodyOnUi{true};
		bool thenRan = false;
		bool thenOnUi = false;

		auto p = pool.Submit(
			[&bodyOnUi](const CancelToken&) -> int
			{
				bodyOnUi.store(
					mocca::detail::ThreadGuard::IsUiThread(),
					std::memory_order_relaxed
				);
				return 7;
			}
		);

		auto chained = p.Then(
			[&thenRan, &thenOnUi](int v) -> int
			{
				thenRan = true;
				thenOnUi = mocca::detail::ThreadGuard::IsUiThread();
				return v + 1;
			}
		);

		ASSERT_TRUE(pumpUntilSettled(chained));
		EXPECT_FALSE(bodyOnUi.load());
		EXPECT_TRUE(thenRan);
		EXPECT_TRUE(thenOnUi);
		ASSERT_NE(chained.TryValue(), nullptr);
		EXPECT_EQ(*chained.TryValue(), 8);
	}

	TEST_F(ConcurrencyTest, ThenAlwaysAsync)
	{
		bool ran = false;
		auto p = mocca::Promise<int>::Resolved(3);
		p.Then(
			[&ran](int) -> int
			{
				ran = true;
				return 0;
			}
		);

		EXPECT_FALSE(ran);
		mocca::async::drainMainThread();
		EXPECT_TRUE(ran);
	}

	TEST_F(ConcurrencyTest, DroppedPendingPromiseReleasesContinuations)
	{
		auto sentinel = std::make_shared<int>(1);
		std::weak_ptr<int> watch = sentinel;

		{
			auto pending = mocca::Promise<int>::New(
				[](auto, auto, const auto&) -> void {}
			);

			pending.Then([sentinel](int v) -> int { return v + *sentinel; });
			sentinel.reset();
			EXPECT_FALSE(watch.expired());
		}

		EXPECT_TRUE(watch.expired());
	}

	TEST_F(ConcurrencyTest, AllSettlesAcrossTicks)
	{
		Pool pool(2);

		mocca::Promise<int>::Resolve resolveLate;
		auto late = mocca::Promise<int>::New(
			[&resolveLate](
				mocca::Promise<int>::Resolve resolve,
				const mocca::Promise<int>::Reject&,
				const CancelToken&
			) -> void { resolveLate = std::move(resolve); }
		);

		auto early = pool.Submit([](const CancelToken&) -> int { return 1; });
		std::vector<mocca::Promise<int>> both{early, late};

		std::optional<int> total;
		auto all = mocca::Promise<int>::All(
			std::span<const mocca::Promise<int>>{both}
		);
		all.Then(
			[&total](std::vector<int> values) -> int
			{
				total = values[0] + values[1];
				return *total;
			}
		);

		ASSERT_TRUE(pumpUntilSettled(early));
		mocca::async::drainMainThread();
		EXPECT_TRUE(all.Pending());

		ASSERT_TRUE(static_cast<bool>(resolveLate));
		resolveLate(41);

		ASSERT_TRUE(pumpUntilSettled(all));
		mocca::async::drainMainThread();
		ASSERT_TRUE(total.has_value());
		EXPECT_EQ(*total, 42);
	}

	TEST_F(ConcurrencyTest, CancelDropsValueContinuations)
	{
		mocca::Promise<int>::Resolve keep;
		CancelToken bodyToken;

		auto p = mocca::Promise<int>::New(
			[&keep, &bodyToken](
				mocca::Promise<int>::Resolve resolve,
				const mocca::Promise<int>::Reject&,
				const CancelToken& token
			) -> void
			{
				keep = std::move(resolve);
				bodyToken = token;
			}
		);

		bool thenRan = false;
		bool caught = false;
		bool sawCancel = false;

		auto handled = p.Then(
							[&thenRan](int) -> int
							{
								thenRan = true;
								return 0;
							}
		)
						   .Catch(
							   [&caught,
								&sawCancel](std::exception_ptr e) -> int
							   {
								   caught = true;
								   try
								   {
									   std::rethrow_exception(std::move(e));
								   }
								   catch (const mocca::async::CancelledError&)
								   {
									   sawCancel = true;
								   }
								   return -1;
							   }
						   );

		p.Cancel();
		EXPECT_FALSE(p.Pending());
		EXPECT_TRUE(bodyToken.Cancelled());

		mocca::async::drainMainThread();

		EXPECT_FALSE(thenRan);
		EXPECT_TRUE(caught);
		EXPECT_TRUE(sawCancel);
		ASSERT_NE(handled.TryValue(), nullptr);
		EXPECT_EQ(*handled.TryValue(), -1);
	}

	TEST_F(ConcurrencyTest, UnhandledRejectionReported)
	{
		auto p = mocca::Promise<int>::Rejected(
			std::make_exception_ptr(std::runtime_error("boom"))
		);
		(void)p;

		mocca::async::drainMainThread();

		EXPECT_TRUE(Saw("unhandled promise rejection: boom"));
	}

	TEST_F(ConcurrencyTest, HandledRejectionNotReported)
	{
		auto p = mocca::Promise<int>::Rejected(
			std::make_exception_ptr(std::runtime_error("quiet"))
		);

		p.Catch([](const std::exception_ptr&) -> int { return 0; });
		mocca::async::drainMainThread();

		EXPECT_FALSE(Saw("unhandled promise rejection"));
	}

	TEST_F(ConcurrencyTest, CancellationIsNotReported)
	{
		mocca::Promise<int>::Resolve keep;
		auto p = mocca::Promise<int>::New(
			[&keep](
				mocca::Promise<int>::Resolve resolve,
				const mocca::Promise<int>::Reject&,
				const CancelToken&
			) -> void { keep = std::move(resolve); }
		);

		p.Cancel();
		mocca::async::drainMainThread();

		EXPECT_FALSE(Saw("unhandled promise rejection"));
	}

	TEST_F(ConcurrencyTest, DefaultPoolStartsAtOneWorker)
	{
		Pool pool;

		EXPECT_EQ(pool.Size(), 1U);
		EXPECT_GE(pool.Max(), 1U);
		EXPECT_FALSE(pool.Inline());
	}

	TEST_F(ConcurrencyTest, PoolGrowsWhenWorkersBusy)
	{
		Pool pool(PoolOptions{.MinThreads = 1, .MaxThreads = 3});

		constexpr int JobCount = 3;
		std::atomic<int> started{0};
		std::atomic<int> count{0};

		std::vector<mocca::Promise<int>> jobs;

		jobs.reserve(JobCount);
		for (int i = 0; i < JobCount; ++i)
		{
			jobs.push_back(pool.Submit(
				[&started, &count](const CancelToken&) -> int
				{
					started.fetch_add(1);

					auto deadline = std::chrono::steady_clock::now() +
									std::chrono::seconds(5);

					while (started.load() < JobCount &&
						   std::chrono::steady_clock::now() < deadline)
					{
						std::this_thread::yield();
					}

					if (started.load() >= JobCount)
					{
						count.fetch_add(1);
					}

					return started.load();
				}
			));
		}

		auto all = mocca::Promise<int>::All(
			std::span<const mocca::Promise<int>>{jobs}
		);

		ASSERT_TRUE(pumpUntilSettled(all, 8000));
		EXPECT_EQ(count.load(), JobCount);
		EXPECT_LE(pool.Size(), 3U);
	}

	TEST_F(ConcurrencyTest, PoolNeverExceedsMaxWorkers)
	{
		Pool pool(PoolOptions{.MinThreads = 1, .MaxThreads = 2});

		std::atomic<std::size_t> peak{0};
		std::vector<mocca::Promise<int>> jobs;

		jobs.reserve(8);
		for (int i = 0; i < 8; ++i)
		{
			jobs.push_back(pool.Submit(
				[&peak, &pool](const CancelToken&) -> int
				{
					peak.store(
						std::max(peak.load(), pool.Size()),
						std::memory_order_relaxed
					);
					std::this_thread::sleep_for(std::chrono::milliseconds(5));
					return 1;
				}
			));
		}

		auto all = mocca::Promise<int>::All(
			std::span<const mocca::Promise<int>>{jobs}
		);

		ASSERT_TRUE(pumpUntilSettled(all));
		EXPECT_LE(peak.load(), 2U);
		EXPECT_LE(pool.Size(), 2U);
	}

	TEST_F(ConcurrencyTest, PoolShrinksBack)
	{
		Pool pool(
			PoolOptions{
				.MinThreads = 1,
				.MaxThreads = 4,
				.IdleTimeout = std::chrono::milliseconds(50),
			}
		);

		std::vector<mocca::Promise<int>> jobs;

		jobs.reserve(4);
		for (int i = 0; i < 4; ++i)
		{
			jobs.push_back(pool.Submit(
				[](const CancelToken&) -> int
				{
					std::this_thread::sleep_for(std::chrono::milliseconds(40));
					return 1;
				}
			));
		}

		auto all = mocca::Promise<int>::All(
			std::span<const mocca::Promise<int>>{jobs}
		);

		ASSERT_TRUE(pumpUntilSettled(all));
		EXPECT_GE(pool.Size(), 1U);

		auto deadline = std::chrono::steady_clock::now() +
						std::chrono::seconds(5);

		while (pool.Size() > 1 && std::chrono::steady_clock::now() < deadline)
		{
			mocca::async::drainMainThread();
			std::this_thread::sleep_for(std::chrono::milliseconds(10));
		}

		EXPECT_EQ(pool.Size(), 1U);
	}

	TEST_F(ConcurrencyTest, PoolHandlesConcurrentSubmitters)
	{
		Pool pool(PoolOptions{.MinThreads = 1, .MaxThreads = 4});

		constexpr int Submitters = 4;
		constexpr int PerSide = 25;

		std::vector<std::vector<mocca::Promise<int>>> sides(Submitters);
		std::vector<std::thread> threads;

		threads.reserve(Submitters);
		for (int t = 0; t < Submitters; ++t)
		{
			threads.emplace_back(
				[&pool, &sides, t]() -> void
				{
					for (int i = 0; i < PerSide; ++i)
					{
						sides[t].push_back(pool.Submit(
							[t, i](const CancelToken&) -> int
							{
								std::this_thread::sleep_for(
									std::chrono::microseconds(50)
								);
								return (t * 1000) + i;
							}
						));
					}
				}
			);
		}

		for (auto& thread : threads)
		{
			thread.join();
		}

		std::vector<mocca::Promise<int>> all;
		for (auto& side : sides)
		{
			all.insert(all.end(), side.begin(), side.end());
		}

		std::atomic<int> seen{0};
		std::atomic<long> sum{0};

		for (auto& promise : all)
		{
			promise.Then(
				[&seen, &sum](int value) -> int
				{
					seen.fetch_add(1);
					sum.fetch_add(value);
					return value;
				}
			);
		}

		auto deadline = std::chrono::steady_clock::now() +
						std::chrono::seconds(10);

		while (seen.load() < Submitters * PerSide &&
			   std::chrono::steady_clock::now() < deadline)
		{
			mocca::async::drainMainThread();
			std::this_thread::sleep_for(std::chrono::milliseconds(1));
		}

		long expected = 0;
		for (int t = 0; t < Submitters; ++t)
		{
			for (int i = 0; i < PerSide; ++i)
			{
				expected += (t * 1000) + i;
			}
		}

		EXPECT_EQ(seen.load(), Submitters * PerSide);
		EXPECT_EQ(sum.load(), expected);
		EXPECT_EQ(pool.Queued(), 0U);
	}

	TEST_F(ConcurrencyTest, CancelFromAnotherThreadIsSafe)
	{
		Pool pool(PoolOptions{.MinThreads = 1, .MaxThreads = 2});

		std::vector<mocca::Promise<int>> promises;

		promises.reserve(50);
		for (int i = 0; i < 50; ++i)
		{
			promises.push_back(pool.Submit(
				[](const CancelToken& token) -> int
				{
					while (!token.Cancelled())
					{
						std::this_thread::yield();
					}
					return 0;
				}
			));
		}

		for (auto& promise : promises)
		{
			promise.Cancel();
		}

		for (auto& promise : promises)
		{
			EXPECT_FALSE(promise.Pending());
		}

		mocca::async::drainMainThread();
		EXPECT_FALSE(Saw("unhandled promise rejection"));
	}
}
