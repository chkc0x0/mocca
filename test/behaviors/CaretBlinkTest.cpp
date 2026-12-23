#include "TestSupport.h"
#include "behaviors/CaretBlink.h"

namespace mtest
{
	using namespace mocca;
	using namespace mocca::styles;

	using CaretBlinkTest = SurfaceTest;

	namespace
	{
		struct Probe
		{
			bool Visible = false;
			bool Enabled = true;
			bool Focused = true;
			bool Composing = false;
			float PeriodMs = 100.0F;
			std::uint64_t Activity = 1;
		};

		auto BlinkProbe(Probe& probe) -> Element
		{
			probe.Visible = behaviors::useCaretBlink({
				.Enabled = probe.Enabled,
				.Focused = probe.Focused,
				.Composing = probe.Composing,
				.PeriodMs = probe.PeriodMs,
				.Activity = probe.Activity,
			});

			return box(
				BoxDescriptor{
					.Style = {Width(px(40)), Height(px(20))},
				}
			);
		}
	}

	TEST_F(CaretBlinkTest, SolidWhileActivityArrives)
	{
		Probe probe;

		auto* s = AddSurface(
			{.Width = 200, .Height = 100, .Title = "caret-blink-activity"},
			[&]() -> Element { return BlinkProbe(probe); }
		);

		Tick(2);

		for (int i = 0; i < 40; ++i)
		{
			++probe.Activity;
			s->MarkDirty();
			Tick();

			ASSERT_TRUE(probe.Visible) << "solid at tick " << i;
		}
	}

	TEST_F(CaretBlinkTest, GoesDarkOnlyAfterIdlePeriod)
	{
		Probe probe;

		AddSurface(
			{.Width = 200, .Height = 100, .Title = "caret-blink-idle"},
			[&]() -> Element { return BlinkProbe(probe); }
		);

		Tick(2);
		ASSERT_TRUE(probe.Visible);

		int firstDark = -1;
		bool sawLight = false;
		for (int i = 0; i < 40; ++i)
		{
			Tick();

			if (!probe.Visible && firstDark < 0)
			{
				firstDark = i;
			}

			if (probe.Visible && firstDark >= 0)
			{
				sawLight = true;
			}
		}

		ASSERT_GE(firstDark, 0);
		EXPECT_GE(firstDark, 5);
		EXPECT_LE(firstDark, 20);
		EXPECT_TRUE(sawLight);
	}

	TEST_F(CaretBlinkTest, NoCaretWhileBlurredOrComposing)
	{
		Probe probe;

		auto* s = AddSurface(
			{.Width = 200, .Height = 100, .Title = "caret-blink-state"},
			[&]() -> Element { return BlinkProbe(probe); }
		);

		Tick(2);
		ASSERT_TRUE(probe.Visible);

		probe.Focused = false;
		s->MarkDirty();
		Tick(2);
		EXPECT_FALSE(probe.Visible) << "a blurred field shows no caret";

		probe.Focused = true;
		probe.Composing = true;
		s->MarkDirty();
		Tick(2);
		EXPECT_FALSE(probe.Visible) << "the IME owns the caret mid-composition";
	}

	TEST_F(CaretBlinkTest, DisabledBlinkKeepsTheCaretSolid)
	{
		Probe probe;
		probe.Enabled = false;

		AddSurface(
			{.Width = 200, .Height = 100, .Title = "caret-blink-solid"},
			[&]() -> Element { return BlinkProbe(probe); }
		);

		Tick(2);

		for (int i = 0; i < 40; ++i)
		{
			Tick();
			ASSERT_TRUE(probe.Visible)
				<< "no blink means no dark phase, tick " << i;
		}
	}
}
