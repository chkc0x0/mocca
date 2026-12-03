#include "../TestSupport.h"
#include "behaviors/State.h"
#include "core/Hooks.h"
#include <vector>

namespace mtest
{
	using namespace mocca::behaviors;
	using ControllableStateTest = SurfaceTest;

	TEST_F(ControllableStateTest, UncontrolledOwnsValue)
	{
		std::function<bool(int)> request;
		std::vector<int> observed;
		std::vector<ChangeReason> lastReason;

		(void)AddSurface(
			{.Width = 100, .Height = 100, .Title = "uncontrolled"},
			[&]() -> mocca::Element
			{
				auto state = useControllableState<int>({
					.DefaultValue = 3,
					.OnChange = [&](const int& next,
									ChangeDetails& details) -> void
					{
						observed.push_back(next);
						lastReason.push_back(details.Reason);
					},
				});

				request = [state](int v) -> bool { return state.Set(v); };

				return box(10, 10);
			}
		);

		Tick();
		ASSERT_TRUE(request);

		ChangeDetails details{.Reason = ChangeReason::Press};
		(void)details;
		EXPECT_TRUE(request(5));
		EXPECT_EQ(observed.back(), 5);

		Tick();
		EXPECT_EQ(observed.size(), 1U);
	}

	TEST_F(ControllableStateTest, RejectsEqualValue)
	{
		std::function<bool(int)> request;
		int changes = 0;

		(void)AddSurface(
			{.Width = 100, .Height = 100, .Title = "equal"},
			[&]() -> mocca::Element
			{
				auto state = useControllableState<int>({
					.DefaultValue = 7,
					.OnChange = [&](const int&, ChangeDetails&) -> void
					{ changes++; },
				});
				request = [state](int v) -> bool { return state.Set(v); };
				return box(10, 10);
			}
		);

		Tick();
		ASSERT_TRUE(request);

		EXPECT_FALSE(request(7));
		EXPECT_EQ(changes, 0);

		EXPECT_TRUE(request(8));
		EXPECT_EQ(changes, 1);
	}

	TEST_F(ControllableStateTest, MultipleSetsInOneFrameUseLiveValue)
	{
		std::function<bool(bool)> set;
		bool seen = false;

		(void)AddSurface(
			{.Width = 100, .Height = 100, .Title = "rapid"},
			[&]() -> mocca::Element
			{
				auto state = useControllableState<bool>(
					{.DefaultValue = false}
				);
				seen = state.Value();
				set = [state](bool v) -> bool { return state.Set(v); };
				return box(10, 10);
			}
		);

		Tick();
		ASSERT_TRUE(set);

		EXPECT_TRUE(set(true));
		EXPECT_TRUE(set(false));
		EXPECT_TRUE(set(true));

		Tick();
		EXPECT_TRUE(seen);
	}

	TEST_F(ControllableStateTest, UpdaterAppliesToLiveValue)
	{
		std::function<bool(bool)> set;
		std::function<bool()> toggle;
		bool seen = true;

		(void)AddSurface(
			{.Width = 100, .Height = 100, .Title = "toggle"},
			[&]() -> mocca::Element
			{
				auto state = useControllableState<bool>(
					{.DefaultValue = false}
				);
				seen = state.Value();
				set = [state](bool v) -> bool { return state.Set(v); };
				toggle = [state]() -> bool
				{ return state.Update([](bool v) -> bool { return !v; }); };
				return box(10, 10);
			}
		);

		Tick();
		ASSERT_TRUE(set);
		ASSERT_TRUE(toggle);

		EXPECT_TRUE(set(true));
		EXPECT_TRUE(toggle());

		Tick();
		EXPECT_FALSE(seen);
	}

	TEST_F(ControllableStateTest, ChangeCallbackCancel)
	{
		std::function<bool(int, ChangeDetails&)> request;
		bool canceledSeen = false;
		int value = -1;

		(void)AddSurface(
			{.Width = 100, .Height = 100, .Title = "cancel"},
			[&]() -> mocca::Element
			{
				auto state = useControllableState<int>({
					.DefaultValue = 0,
					.OnChange = [&](const int& next,
									ChangeDetails& details) -> void
					{
						if (next > 5)
						{
							details.Cancel();
						}
					},
				});
				value = state.Value();
				request = [state,
						   &canceledSeen](int v, ChangeDetails& d) -> bool
				{
					bool accepted = state.Set(v, d);
					canceledSeen = d.Canceled;
					return accepted;
				};
				return box(10, 10);
			}
		);

		Tick();
		ASSERT_TRUE(request);

		ChangeDetails details{};
		EXPECT_FALSE(request(10, details));
		EXPECT_TRUE(canceledSeen);
		Tick();
		EXPECT_EQ(value, 0);

		ChangeDetails ok{};
		EXPECT_TRUE(request(2, ok));
		Tick();
		EXPECT_EQ(value, 2);
	}

	TEST_F(ControllableStateTest, ControlledDefersToCaller)
	{
		std::function<bool(int)> request;
		int lastRequested = -1;
		int seenValue = -1;

		(void)AddSurface(
			{.Width = 100, .Height = 100, .Title = "controlled"},
			[&]() -> mocca::Element
			{
				auto state = useControllableState<int>({
					.Value = 42,
					.OnChange = [&](const int& next, ChangeDetails&) -> void
					{ lastRequested = next; },
				});
				seenValue = state.Value();
				request = [state](int v) -> bool { return state.Set(v); };
				return box(10, 10);
			}
		);

		Tick();
		ASSERT_TRUE(request);
		EXPECT_EQ(seenValue, 42);

		EXPECT_TRUE(request(43));
		EXPECT_EQ(lastRequested, 43);

		Tick();
		EXPECT_EQ(seenValue, 42);
	}

	TEST_F(ControllableStateTest, ControlledVisibleOnNextRender)
	{
		int controlledValue = 1;
		std::function<void()> redraw;
		int seen = -1;

		(void)AddSurface(
			{.Width = 100, .Height = 100, .Title = "controlled2"},
			[&]() -> mocca::Element
			{
				auto [tick, setTick] = mocca::useState(0);
				redraw = [setTick, tick]() -> void { setTick(tick + 1); };
				auto state = useControllableState<int>(
					{.Value = controlledValue}
				);
				seen = state.Value();
				return box(10, 10);
			}
		);

		Tick();
		EXPECT_EQ(seen, 1);

		controlledValue = 9;
		redraw();
		Tick();
		EXPECT_EQ(seen, 9);
	}

	TEST_F(ControllableStateTest, UpdateAppliesUpdater)
	{
		std::function<bool()> bump;
		int value = 0;

		(void)AddSurface(
			{.Width = 100, .Height = 100, .Title = "update"},
			[&]() -> mocca::Element
			{
				auto state = useControllableState<int>({.DefaultValue = 4});
				value = state.Value();
				bump = [state]() -> bool
				{ return state.Update([](const int& v) { return v * 2; }); };
				return box(10, 10);
			}
		);

		Tick();
		EXPECT_TRUE(bump());
		Tick();
		EXPECT_EQ(value, 8);
	}
}
