#include "TestSupport.h"
#include "core/Timer.h"
#include "core/Hooks.h"
#include "core/async/Promise.h"
#include <exception>
#include <string>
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
