#include "TestSupport.h"
#include "core/Timer.h"
#include "core/Hooks.h"
#include "core/async/Promise.h"
#include "core/async/ThreadPool.h"
#include <atomic>
#include <chrono>
#include <exception>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace mtest
{
	using TimerTest = SurfaceTest;

	struct Log
	{
		std::vector<std::string> Order;
		int Fires = 0;
		bool OnUiThread = true;
		bool FrameArmed = false;
		bool RenderSawFrame = false;
		int Renders = 0;
	};

	auto l() -> Log&
	{
		static Log log;
		return log;
	}

	auto reset() -> void
	{
		l() = Log{};
	}

	int g_chainFires = 0;

	void chainStep()
	{
		g_chainFires++;
		mocca::setTimeout(0.0, chainStep);
	}

	TEST_F(TimerTest, TimeoutWaitsForDeadline)
	{
		reset();

		auto id = mocca::setTimeout(10.0, []() -> void { l().Fires++; });
		EXPECT_NE(id, 0U);
		EXPECT_EQ(l().Fires, 0);
		EXPECT_EQ(App().Timers().Count(), 1U);

		Tick();
		EXPECT_EQ(l().Fires, 1);
		EXPECT_EQ(App().Timers().Count(), 0U);

		Tick(3);
		EXPECT_EQ(l().Fires, 1);
	}

	TEST_F(TimerTest, ZeroTimeoutRunsOnNextTick)
	{
		reset();

		mocca::setTimeout(0.0, []() -> void { l().Fires++; });
		EXPECT_EQ(l().Fires, 0);

		Tick();
		EXPECT_EQ(l().Fires, 1);
	}

	TEST_F(TimerTest, DueTimersOrder)
	{
		reset();

		mocca::setTimeout(30.0, []() -> void { l().Order.emplace_back("c"); });
		mocca::setTimeout(0.0, []() -> void { l().Order.emplace_back("a"); });
		mocca::setTimeout(10.0, []() -> void { l().Order.emplace_back("b"); });

		EXPECT_TRUE(l().Order.empty()) << "arming must not fire anything";

		Tick();
		EXPECT_EQ(l().Order, (std::vector<std::string>{"a", "b"}));

		Tick();
		EXPECT_EQ(l().Order, (std::vector<std::string>{"a", "b", "c"}));
	}

	TEST_F(TimerTest, EqualDeadlinesKeepInsertionOrder)
	{
		reset();

		for (int i = 0; i < 4; ++i)
		{
			mocca::setTimeout(
				5.0,
				[i]() -> void { l().Order.emplace_back(std::to_string(i)); }
			);
		}

		Tick();
		EXPECT_EQ(l().Order, (std::vector<std::string>{"0", "1", "2", "3"}));
	}

	TEST_F(TimerTest, ClearTimerCancels)
	{
		reset();

		auto id = mocca::setTimeout(0.0, []() -> void { l().Fires++; });

		EXPECT_FALSE(mocca::clearTimer(0));
		EXPECT_TRUE(mocca::clearTimer(id));
		EXPECT_FALSE(mocca::clearTimer(id));
		EXPECT_FALSE(App().Timers().Has(id));

		Tick(2);
		EXPECT_EQ(l().Fires, 0);
	}

	TEST_F(TimerTest, TimerCanClearAnotherTimerBeforeItFires)
	{
		reset();

		mocca::TimerId second = 0;
		mocca::setTimeout(
			0.0,
			[&second]() -> void
			{
				l().Order.emplace_back("first");
				mocca::clearTimer(second);
			}
		);
		second = mocca::setTimeout(
			0.0,
			[]() -> void { l().Order.emplace_back("second"); }
		);

		Tick();
		EXPECT_EQ(l().Order, (std::vector<std::string>{"first"}));
	}

	TEST_F(TimerTest, IntervalKeepsCadence)
	{
		reset();

		auto id = mocca::setInterval(32.0, []() -> void { l().Fires++; });

		Tick();
		EXPECT_EQ(l().Fires, 0);

		Tick();
		EXPECT_EQ(l().Fires, 1);

		Tick(3);
		EXPECT_EQ(l().Fires, 2);

		EXPECT_TRUE(mocca::clearTimer(id));
		Tick(10);
		EXPECT_EQ(l().Fires, 2);
	}

	TEST_F(TimerTest, IntervalCanClearItself)
	{
		reset();

		mocca::TimerId id = 0;
		id = mocca::setInterval(
			0.0,
			[&id]() -> void
			{
				l().Fires++;
				mocca::clearTimer(id);
			}
		);

		Tick(3);
		EXPECT_EQ(l().Fires, 1);
	}

	TEST_F(TimerTest, ZeroIntervalFiresOncePerFrame)
	{
		reset();

		auto id = mocca::setInterval(0.0, []() -> void { l().Fires++; });

		Tick(5);
		EXPECT_EQ(l().Fires, 5);

		mocca::clearTimer(id);
		Tick(2);
		EXPECT_EQ(l().Fires, 5);
	}

	TEST_F(TimerTest, ZeroTimeoutChainCappedPerFrame)
	{
		g_chainFires = 0;

		mocca::setTimeout(0.0, chainStep);
		Tick();

		EXPECT_EQ(
			g_chainFires,
			static_cast<int>(mocca::TimerQueue::MaxPerDrain)
		);

		Tick();
		EXPECT_EQ(
			g_chainFires,
			static_cast<int>(mocca::TimerQueue::MaxPerDrain) * 2
		);

		App().Timers().ClearAll();
	}

	TEST_F(TimerTest, ManyDueTimersAreCappedPerFrame)
	{
		reset();

		for (int i = 0; i < 100; ++i)
		{
			mocca::setTimeout(0.0, []() -> void { l().Fires++; });
		}

		Tick();
		EXPECT_EQ(l().Fires, static_cast<int>(mocca::TimerQueue::MaxPerDrain));

		Tick();
		EXPECT_EQ(l().Fires, 100);
	}

	TEST_F(TimerTest, RequestFrameRunsBeforeLayout)
	{
		reset();

		AddSurface(
			{
				.Width = 100,
				.Height = 100,
				.Title = "raf",
			},
			[]() -> mocca::Element
			{
				l().Renders++;
				l().RenderSawFrame = l().RenderSawFrame || l().FrameArmed;
				return box(50, 50);
			}
		);

		mocca::requestFrame(
			[]() -> void
			{
				l().Order.emplace_back("frame");
				l().FrameArmed = true;
			}
		);

		Tick();
		EXPECT_EQ(l().Order, (std::vector<std::string>{"frame"}));
		EXPECT_TRUE(l().RenderSawFrame);

		Tick();
		EXPECT_EQ(l().Order.size(), 1U);
	}

	TEST_F(TimerTest, TimerCallbacksRunOnUiThread)
	{
		reset();

		mocca::setTimeout(
			0.0,
			[]() -> void
			{ l().OnUiThread = mocca::Application::IsMainThread(); }
		);

		Tick();
		EXPECT_TRUE(l().OnUiThread);
	}

	TEST_F(TimerTest, SleepPromise)
	{
		reset();

		bool done = false;
		mocca::async::sleep(20.0).Then([&done]() -> void { done = true; });

		Tick();
		EXPECT_FALSE(done);

		Tick();
		EXPECT_TRUE(done);
	}

	TEST_F(TimerTest, SleepPromiseCancel)
	{
		reset();

		bool done = false;
		auto p = mocca::async::sleep(10.0);
		p.Then([&done]() -> void { done = true; });
		EXPECT_EQ(App().Timers().Count(), 1U);

		p.Cancel();
		EXPECT_EQ(App().Timers().Count(), 0U);

		Tick(4);
		EXPECT_FALSE(done);
	}

	TEST_F(TimerTest, TimeoutRejectsWhenPromiseTooSlow)
	{
		reset();

		auto never = mocca::Promise<int>::New(
			[](auto, auto, const auto&) -> void {}
		);

		std::exception_ptr error;
		mocca::Promise<int>::Timeout(never, 10.0)
			.Catch(
				[&error](std::exception_ptr e) -> int
				{
					error = std::move(e);
					return 0;
				}
			);

		Tick();

		ASSERT_NE(error, nullptr);
		bool timedOut = false;
		try
		{
			std::rethrow_exception(error);
		}
		catch (const mocca::async::TimeoutError&)
		{
			timedOut = true;
		}
		EXPECT_TRUE(timedOut);
	}

	TEST_F(TimerTest, TimeoutDroppedWhenPromiseWins)
	{
		reset();

		bool ok = false;
		mocca::Promise<int>::Timeout(mocca::Promise<int>::Resolved(7), 500.0)
			.Then([&ok](int v) -> void { ok = (v == 7); });

		EXPECT_EQ(App().Timers().Count(), 1U);

		Tick();
		EXPECT_TRUE(ok);
		EXPECT_EQ(App().Timers().Count(), 0U);
	}

	TEST_F(TimerTest, NextWakeDelayTracksEarliestDeadline)
	{
		reset();

		EXPECT_EQ(App().NextWakeDelayMs(), -1);

		mocca::setTimeout(100.0, []() -> void {});
		auto delay = App().NextWakeDelayMs();
		EXPECT_DOUBLE_EQ(delay, 100.0);

		Tick();
		delay = App().NextWakeDelayMs();
		EXPECT_DOUBLE_EQ(delay, 84.0);

		mocca::setTimeout(0.0, []() -> void {});
		delay = App().NextWakeDelayMs();
		EXPECT_DOUBLE_EQ(delay, 0.0);
	}

	TEST_F(TimerTest, NextWakeDelayZeroWhileAnimating)
	{
		reset();

		auto* s = AddSurface(
			{
				.Width = 100,
				.Height = 100,
				.Title = "anim",
			},
			[]() -> mocca::Element
			{
				auto [color, animate] = mocca::useAnimation(
					l().FrameArmed ? mocca::colors::White
								   : mocca::colors::Black,
					mocca::anim::presets::springs::Smooth,
					0.5F
				);
				(void)animate;
				return box(40, 40, color);
			}
		);

		Tick();
		EXPECT_DOUBLE_EQ(App().NextWakeDelayMs(), -1);

		l().FrameArmed = true;
		s->MarkDirty();
		Tick();
		auto delay = App().NextWakeDelayMs();
		EXPECT_DOUBLE_EQ(delay, 0.0);
	}

	TEST_F(TimerTest, NextWakeDelayZeroWhileStyleTransitions)
	{
		reset();

		auto* s = AddSurface(
			{
				.Width = 100,
				.Height = 100,
				.Title = "transition",
			},
			[]() -> mocca::Element
			{
				auto color = l().FrameArmed ? mocca::colors::White
											: mocca::colors::Black;

				return mocca::box(
					mocca::BoxDescriptor{
						.Style = {
							mocca::styles::Width(mocca::styles::px(40)),
							mocca::styles::Height(mocca::styles::px(40)),
							mocca::styles::BackgroundColor(color),
							mocca::styles::Transition(
								mocca::styles::StyleProperty::All,
								mocca::anim::presets::springs::Smooth
							),
						},
					}
				);
			}
		);

		Tick();
		EXPECT_DOUBLE_EQ(App().NextWakeDelayMs(), -1);

		l().FrameArmed = true;
		s->MarkDirty();
		Tick();
		auto delay = App().NextWakeDelayMs();
		EXPECT_DOUBLE_EQ(delay, 0.0);
	}

	template <class P>
	auto pumpTicks(SurfaceTest& test, P& promise, int frames = 600) -> bool
	{
		for (int i = 0; i < frames; ++i)
		{
			test.Step();
			if (!promise.Pending())
			{
				mocca::async::drainMainThread();
				return true;
			}

			std::this_thread::sleep_for(std::chrono::milliseconds(1));
		}

		return !promise.Pending();
	}

	template <class Predicate>
	auto drainUntil(Predicate reached, int spins = 4000) -> bool
	{
		for (int i = 0; i < spins; ++i)
		{
			mocca::async::drainMainThread();

			if (reached())
			{
				return true;
			}

			std::this_thread::sleep_for(std::chrono::milliseconds(1));
		}

		return reached();
	}

	template <class Predicate>
	auto pumpUntil(SurfaceTest& test, Predicate reached, int frames = 600)
		-> bool
	{
		for (int i = 0; i < frames; ++i)
		{
			test.Step();

			if (reached())
			{
				return true;
			}

			std::this_thread::sleep_for(std::chrono::milliseconds(1));
		}

		return reached();
	}

	TEST_F(TimerTest, BgTimeoutRunsOnWorkerThenMain)
	{
		reset();

		mocca::async::ThreadPool pool(2);

		std::atomic<bool> bodyOnUiThread{true};
		auto workerId = std::thread::id{};
		auto continuationOnUiThread = false;
		auto value = 0;

		auto promise = pool.Defer(
			10.0,
			[&bodyOnUiThread,
			 &workerId](const mocca::async::CancelToken&) -> int
			{
				bodyOnUiThread = mocca::Application::IsMainThread();
				workerId = std::this_thread::get_id();
				return 21;
			}
		);

		promise.Then(
			[&continuationOnUiThread, &value](int v) -> void
			{
				continuationOnUiThread = mocca::Application::IsMainThread();
				value = v;
			}
		);

		EXPECT_EQ(l().Fires, 0);
		ASSERT_TRUE(pumpTicks(*this, promise));

		EXPECT_FALSE(bodyOnUiThread);
		EXPECT_NE(workerId, std::this_thread::get_id());
		EXPECT_TRUE(continuationOnUiThread);
		EXPECT_EQ(value, 21);
	}

	TEST_F(TimerTest, BgTimeoutRespectsDeadline)
	{
		reset();

		mocca::async::ThreadPool pool(1);

		auto ran = false;
		auto promise = pool.Defer(
			100.0,
			[&ran](const mocca::async::CancelToken&) -> void { ran = true; }
		);

		Tick();
		EXPECT_FALSE(ran);
		EXPECT_TRUE(promise.Pending());

		ASSERT_TRUE(pumpTicks(*this, promise));
		EXPECT_TRUE(ran);
	}

	TEST_F(TimerTest, BgTimeoutCancelDropsJob)
	{
		reset();

		mocca::async::ThreadPool pool(1);

		std::atomic<int> ran{0};
		auto promise = pool.Defer(
			10.0,
			[&ran](const mocca::async::CancelToken&) -> void
			{ ran.fetch_add(1); }
		);

		EXPECT_EQ(App().Timers().Count(), 1U);
		promise.Cancel();
		EXPECT_EQ(App().Timers().Count(), 0U);

		Tick(4);
		EXPECT_EQ(ran.load(), 0);
	}

	TEST_F(TimerTest, BgTimeoutSeesCancelInsideBody)
	{
		reset();

		mocca::async::ThreadPool pool(1);

		std::atomic<bool> sawCancel{false};
		auto promise = pool.Defer(
			0.0,
			[&sawCancel](const mocca::async::CancelToken& token) -> void
			{
				for (int i = 0; i < 4000; ++i)
				{
					if (token.Cancelled())
					{
						sawCancel = true;
						return;
					}

					std::this_thread::sleep_for(std::chrono::microseconds(200));
				}
			}
		);

		Step();
		promise.Cancel();

		for (int i = 0; i < 400 && !sawCancel.load(); ++i)
		{
			std::this_thread::sleep_for(std::chrono::milliseconds(1));
			Step();
		}

		EXPECT_TRUE(sawCancel);
		pool.WaitIdle();
	}

	TEST_F(TimerTest, BgWorkDoesNotBlockUiTimers)
	{
		reset();

		mocca::async::ThreadPool pool(2);

		std::atomic<bool> workerStarted{false};
		auto done = false;

		auto job = pool.Submit(
			[&workerStarted](const mocca::async::CancelToken&) -> void
			{
				workerStarted = true;
				std::this_thread::sleep_for(std::chrono::milliseconds(120));
			}
		);

		auto ticksWhileBusy = 0;
		auto interval = mocca::setInterval(
			16.0,
			[&ticksWhileBusy]() -> void { ticksWhileBusy++; }
		);

		for (int i = 0; i < 200 && !workerStarted.load(); ++i)
		{
			std::this_thread::sleep_for(std::chrono::milliseconds(1));
		}

		for (int i = 0; i < 4; ++i)
		{
			Tick();
		}

		mocca::clearTimer(interval);
		job.Then([&done]() -> void { done = true; });

		ASSERT_TRUE(pumpUntil(*this, [&done]() -> bool { return done; }));
		EXPECT_GE(ticksWhileBusy, 4);
	}

	TEST_F(TimerTest, BgTimeoutPropagatesBodyThrow)
	{
		reset();

		mocca::async::ThreadPool pool(1);

		std::exception_ptr error;
		auto promise = pool.Defer(
			0.0,
			[](const mocca::async::CancelToken&) -> int
			{ throw std::runtime_error("boom"); }
		);

		promise.Catch(
			[&error](std::exception_ptr e) -> int
			{
				error = std::move(e);
				return 0;
			}
		);

		ASSERT_TRUE(
			pumpUntil(*this, [&error]() -> bool { return error != nullptr; })
		);
		ASSERT_NE(error, nullptr);

		auto message = std::string{};
		try
		{
			std::rethrow_exception(error);
		}
		catch (const std::exception& e)
		{
			message = e.what();
		}
		EXPECT_EQ(message, "boom");
	}

	TEST_F(TimerTest, BgTimeoutUsesAppPool)
	{
		reset();

		std::atomic<bool> ran{false};
		auto value = 0;

		auto promise = mocca::async::setTimeoutBg(
			0.0,
			[&ran](const mocca::async::CancelToken&) -> int
			{
				ran = true;
				return 3;
			}
		);

		promise.Then([&value](int v) -> void { value = v; });

		ASSERT_TRUE(
			pumpUntil(*this, [&value]() -> bool { return value == 3; })
		);
		EXPECT_TRUE(ran);
	}

	TEST_F(TimerTest, BgIntervalRepeatsOnPool)
	{
		reset();

		mocca::async::ThreadPool pool(2);

		std::atomic<int> runs{0};
		auto interval = pool.DeferInterval(
			16.0,
			[&runs](const mocca::async::CancelToken&) -> bool
			{
				runs.fetch_add(1);
				return true;
			}
		);

		EXPECT_NE(interval.Id, 0U);
		EXPECT_EQ(App().Timers().Count(), 1U);

		ASSERT_TRUE(
			pumpUntil(*this, [&runs]() -> bool { return runs.load() >= 3; })
		);

		interval.Cancel();
		EXPECT_EQ(App().Timers().Count(), 0U);

		pool.WaitIdle();

		auto after = runs.load();
		Tick(3);
		EXPECT_EQ(runs.load(), after);
	}

	TEST_F(TimerTest, BgIntervalSkipsTicksWhenBodyBusy)
	{
		reset();

		mocca::async::ThreadPool pool(1);

		std::atomic<int> started{0};
		std::atomic<bool> release{false};

		auto interval = pool.DeferInterval(
			16.0,
			[&started, &release](const mocca::async::CancelToken&) -> bool
			{
				started.fetch_add(1);

				while (!release.load())
				{
					std::this_thread::sleep_for(std::chrono::milliseconds(1));
				}

				return true;
			}
		);

		Step();
		ASSERT_TRUE(pumpUntil(
			*this,
			[&started]() -> bool { return started.load() == 1; }
		));

		Tick(4);
		EXPECT_EQ(started.load(), 1);

		release = true;
		ASSERT_TRUE(pumpUntil(
			*this,
			[&started]() -> bool { return started.load() >= 2; }
		));

		interval.Cancel();
		Tick(2);

		pool.WaitIdle();
	}

	TEST_F(TimerTest, BgIntervalStopsAtReturnFalse)
	{
		reset();

		mocca::async::ThreadPool pool(1);

		std::atomic<int> runs{0};
		auto interval = pool.DeferInterval(
			16.0,
			[&runs](const mocca::async::CancelToken&) -> bool
			{
				runs.fetch_add(1);
				return false;
			}
		);

		ASSERT_TRUE(
			pumpUntil(*this, [&runs]() -> bool { return runs.load() == 1; })
		);

		EXPECT_TRUE(pumpUntil(
			*this,
			[this]() -> bool { return App().Timers().Count() == 0; }
		));

		Tick(4);
		pool.WaitIdle();
		EXPECT_EQ(runs.load(), 1);
		EXPECT_FALSE(App().Timers().Has(interval.Id));
	}

	TEST_F(TimerTest, BgIntervalCancelFlipsToken)
	{
		reset();

		mocca::async::ThreadPool pool(1);

		std::atomic<bool> sawCancel{false};
		auto interval = pool.DeferInterval(
			16.0,
			[&sawCancel](const mocca::async::CancelToken& token) -> bool
			{
				for (int i = 0; i < 4000; ++i)
				{
					if (token.Cancelled())
					{
						sawCancel = true;
						return false;
					}

					std::this_thread::sleep_for(std::chrono::microseconds(200));
				}

				return true;
			}
		);

		Step();
		interval.Cancel();

		for (int i = 0; i < 400 && !sawCancel.load(); ++i)
		{
			std::this_thread::sleep_for(std::chrono::milliseconds(1));
			Step();
		}

		EXPECT_TRUE(sawCancel);
		pool.WaitIdle();
	}

	TEST_F(TimerTest, BgIntervalStopsWhenBodyThrows)
	{
		reset();

		mocca::async::ThreadPool pool(1);

		std::atomic<int> runs{0};
		auto interval = pool.DeferInterval(
			16.0,
			[&runs](const mocca::async::CancelToken&) -> bool
			{
				runs.fetch_add(1);
				throw std::runtime_error("poll failed");
			}
		);

		ASSERT_TRUE(
			pumpUntil(*this, [&runs]() -> bool { return runs.load() == 1; })
		);

		EXPECT_TRUE(pumpUntil(
			*this,
			[this]() -> bool { return App().Timers().Count() == 0; }
		));

		EXPECT_TRUE(Saw("background interval body threw"));
		pool.WaitIdle();
	}

	TEST_F(TimerTest, BgIntervalUsesAppPool)
	{
		reset();

		std::atomic<int> runs{0};
		auto interval = mocca::async::setIntervalBg(
			16.0,
			[&runs](const mocca::async::CancelToken&) -> bool
			{
				runs.fetch_add(1);
				return runs.load() < 2;
			}
		);

		EXPECT_NE(interval.Id, 0U);
		Tick(2);

		ASSERT_TRUE(
			pumpUntil(*this, [&runs]() -> bool { return runs.load() >= 2; })
		);
		EXPECT_EQ(runs.load(), 2);

		interval.Cancel();
		App().Concurrency().WaitIdle();
	}

	TEST(TimerQueueUnit, StandaloneQueueOrdersAndRearms)
	{
		mocca::TimerQueue queue;
		std::vector<std::string> order;

		auto a = queue.SetTimeout(
			5.0,
			[&order]() -> void { order.emplace_back("a"); }
		);
		auto b = queue.SetInterval(
			10.0,
			[&order]() -> void { order.emplace_back("b"); }
		);
		queue.SetTimeout(1.0, [&order]() -> void { order.emplace_back("c"); });

		EXPECT_EQ(queue.Count(), 3U);
		EXPECT_EQ(queue.FireDue(0.0), 0U) << "nothing is due yet";

		EXPECT_EQ(queue.FireDue(5.0), 2U);
		EXPECT_EQ(order, (std::vector<std::string>{"c", "a"}));

		EXPECT_EQ(queue.FireDue(5.0), 0U);
		EXPECT_TRUE(queue.Has(b));
		EXPECT_FALSE(queue.Has(a));

		EXPECT_EQ(queue.FireDue(100.0), 1U);
		EXPECT_EQ(order, (std::vector<std::string>{"c", "a", "b"}));

		queue.ClearAll();
		EXPECT_EQ(queue.Count(), 0U);
		EXPECT_DOUBLE_EQ(queue.NextDelayMs(0.0), -1);
	}
}
