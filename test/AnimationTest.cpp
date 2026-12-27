#include "TestSupport.h"
#include "anim/AnimatedValue.h"
#include "anim/Curve.h"
#include "anim/Interpolate.h"
#include "anim/Presets.h"
#include "anim/Spring.h"
#include "anim/Timeline.h"
#include "core/Hooks.h"
#include "style/StyleBuilder.h"
#include "style/StyleValue.h"
#include "yoga/YGNodeLayout.h"
#include <algorithm>
#include <cmath>
#include <optional>

namespace mtest
{
	using AnimationTest = SurfaceTest;

	TEST(AnimationMath, BezierEndpoints)
	{
		EXPECT_FLOAT_EQ(
			mocca::anim::sample(mocca::anim::presets::cubic::InOut, 0.0F),
			0.0F
		);
		EXPECT_FLOAT_EQ(
			mocca::anim::sample(mocca::anim::presets::cubic::InOut, 1.0F),
			1.0F
		);
	}

	TEST(AnimationMath, SpringSettles)
	{
		mocca::anim::SpringState state;
		auto curve = mocca::anim::spring(200.0F, 20.0F);
		float value = 0.0F;
		for (int i = 0; i < 400; ++i)
		{
			value = mocca::anim::springStep(
				value,
				1.0F,
				state,
				curve,
				1.0F / 60.0F
			);
		}
		EXPECT_NEAR(value, 1.0F, 1e-2F);
		EXPECT_TRUE(mocca::anim::springSettled(value, 1.0F, state));
	}

	TEST(AnimationMath, SpringMatchesAnalytic)
	{
		auto critical = mocca::anim::spring(169.0F, 26.0F, 1.0F);
		auto sampler = mocca::anim::SpringSampler::Create(critical, 0.0F, 1.0F);
		EXPECT_FLOAT_EQ(sampler.Position(0.0F), 0.0F);
		float expectedPos = 1.0F - (14.0F * std::exp(-13.0F));
		float expectedVel = 169.0F * std::exp(-13.0F);
		EXPECT_NEAR(sampler.Position(1.0F), expectedPos, 1e-5F);
		EXPECT_NEAR(sampler.Velocity(1.0F), expectedVel, 1e-4F);

		auto bouncy = mocca::anim::spring(1000.0F, 1.5F, 0.1F);
		auto bouncySampler =
			mocca::anim::SpringSampler::Create(bouncy, 0.0F, 1.0F);
		float peak = 0.0F;
		for (int i = 1; i <= 2000; ++i)
		{
			peak = std::max(
				peak,
				bouncySampler.Position(static_cast<float>(i) / 4000.0F)
			);
		}
		EXPECT_NEAR(peak, 1.790F, 0.005F);

		auto over = mocca::anim::spring(100.0F, 40.0F, 1.0F);
		auto overSampler = mocca::anim::SpringSampler::Create(over, 0.0F, 1.0F);
		float previous = 0.0F;
		for (int i = 1; i <= 50; ++i)
		{
			float pos = overSampler.Position(static_cast<float>(i) * 0.1F);
			EXPECT_GE(pos, previous - 1e-5F);
			EXPECT_LE(pos, 1.0F + 1e-5F);
			previous = pos;
		}
		EXPECT_GT(previous, 0.99F);
		EXPECT_FLOAT_EQ(overSampler.Velocity(0.0F), 0.0F);

		auto kickSampler =
			mocca::anim::SpringSampler::Create(critical, 0.0F, 1.0F, 2.0F);
		EXPECT_FLOAT_EQ(kickSampler.Velocity(0.0F), 2.0F);
		EXPECT_GT(kickSampler.Position(0.05F), 0.0F);
	}

	TEST(AnimationMath, SpringFrameRateIndependent)
	{
		auto curve = mocca::anim::spring(1000.0F, 1.5F, 0.1F);
		mocca::anim::SpringState at60;
		mocca::anim::SpringState at144;
		float v60 = 0.0F;
		float v144 = 0.0F;

		for (int i = 0; i < 15; ++i)
		{
			v60 = mocca::anim::springStep(v60, 1.0F, at60, curve, 1.0F / 60.0F);
		}
		for (int i = 0; i < 36; ++i)
		{
			v144 = mocca::anim::springStep(
				v144,
				1.0F,
				at144,
				curve,
				1.0F / 144.0F
			);
		}

		EXPECT_NEAR(v60, v144, 1e-4F);
		EXPECT_NEAR(at60.Velocity, at144.Velocity, 1e-3F);

		mocca::anim::SpringState zero;
		EXPECT_FLOAT_EQ(
			mocca::anim::springStep(0.25F, 1.0F, zero, curve, 0.0F),
			0.25F
		);
		EXPECT_FALSE(zero.Anchored);
	}

	TEST(AnimationMath, SpringRetargetKeepsVelocity)
	{
		auto curve = mocca::anim::spring(200.0F, 18.0F, 1.0F);
		mocca::anim::AnimatedValue<float> value;
		value.Jump(0.0F);
		value.Start(1.0F, 0.0F, curve);
		for (int i = 0; i < 6; ++i)
		{
			value.Advance(1.0F / 60.0F);
		}
		float before = value.Value;
		EXPECT_GT(value.Spring.Velocity, 0.0F);

		value.Start(0.0F, 0.0F, curve);
		EXPECT_LT(value.Spring.Velocity, 0.0F);
		value.Advance(1.0F / 120.0F);
		EXPECT_GT(value.Value, before);

		mocca::anim::AnimatedValue<float> tween;
		tween.Jump(0.0F);
		tween.Start(1.0F, 1.0F, mocca::anim::presets::cubic::Linear);
		tween.Advance(0.25F);
		tween.Start(0.0F, 1.0F, mocca::anim::presets::cubic::Linear);
		EXPECT_FLOAT_EQ(tween.Spring.Velocity, 0.0F);

		mocca::anim::AnimatedValue<float> kicked;
		kicked.Jump(0.0F);
		kicked.Start(1.0F, 0.0F, curve, 2.0F);
		EXPECT_FLOAT_EQ(kicked.Spring.Velocity, 2.0F);
		kicked.Advance(1.0F / 120.0F);
		EXPECT_GT(kicked.Value, 0.01F);

		for (int i = 0; i < 400; ++i)
		{
			value.Advance(1.0F / 60.0F);
		}
		EXPECT_FALSE(value.Active);
		value.Start(1.0F, 0.0F, curve);
		EXPECT_FLOAT_EQ(value.Spring.Velocity, 0.0F);
	}

	TEST(AnimationMath, SpringDurationUpperBound)
	{
		auto curves = {
			mocca::anim::spring(200.0F, 18.0F, 1.0F),
			mocca::anim::spring(169.0F, 26.0F, 1.0F),
			mocca::anim::spring(100.0F, 40.0F, 1.0F),
			mocca::anim::springPerceptual(0.4F, 0.0F),
		};
		for (const auto& curve : curves)
		{
			float duration = mocca::anim::springDuration(curve);
			EXPECT_GT(duration, 0.0F);
			EXPECT_LT(duration, 5.0F);

			mocca::anim::SpringState state;
			float value = 0.0F;
			float settledAt = 0.0F;
			for (int i = 0; i < 1000; ++i)
			{
				constexpr float Dt = 1.0F / 120.0F;
				value = mocca::anim::springStep(value, 1.0F, state, curve, Dt);
				if (mocca::anim::springSettled(value, 1.0F, state))
				{
					settledAt = static_cast<float>(i + 1) * Dt;
					break;
				}
			}
			EXPECT_GT(settledAt, 0.0F);
			EXPECT_LE(settledAt, duration + (1.0F / 120.0F));
		}
	}

	TEST(AnimationMath, StepEasing)
	{
		auto end = mocca::anim::steps(4);
		EXPECT_FLOAT_EQ(mocca::anim::sample(end, 0.0F), 0.0F);
		EXPECT_FLOAT_EQ(mocca::anim::sample(end, 0.2F), 0.0F);
		EXPECT_FLOAT_EQ(mocca::anim::sample(end, 0.25F), 0.25F);
		EXPECT_FLOAT_EQ(mocca::anim::sample(end, 0.99F), 0.75F);
		EXPECT_FLOAT_EQ(mocca::anim::sample(end, 1.0F), 1.0F);

		auto start = mocca::anim::steps(4, mocca::anim::StepJump::Start);
		EXPECT_FLOAT_EQ(mocca::anim::sample(start, 0.0F), 0.25F);
		EXPECT_FLOAT_EQ(mocca::anim::sample(start, 0.2F), 0.25F);
		EXPECT_FLOAT_EQ(mocca::anim::sample(start, 0.3F), 0.5F);
		EXPECT_FLOAT_EQ(mocca::anim::sample(start, 1.0F), 1.0F);

		auto none = mocca::anim::steps(4, mocca::anim::StepJump::None);
		EXPECT_FLOAT_EQ(mocca::anim::sample(none, 0.0F), 0.0F);
		EXPECT_FLOAT_EQ(mocca::anim::sample(none, 0.3F), 1.0F / 3.0F);
		EXPECT_FLOAT_EQ(mocca::anim::sample(none, 1.0F), 1.0F);

		auto both = mocca::anim::steps(2, mocca::anim::StepJump::Both);
		EXPECT_NEAR(mocca::anim::sample(both, 0.0F), 1.0F / 3.0F, 1e-6F);
		EXPECT_NEAR(mocca::anim::sample(both, 0.6F), 2.0F / 3.0F, 1e-6F);
		EXPECT_FLOAT_EQ(mocca::anim::sample(both, 1.0F), 1.0F);

		EXPECT_FLOAT_EQ(
			mocca::anim::sample(
				mocca::anim::presets::cubic::OvershootOut,
				-0.5F
			),
			0.0F
		);
		EXPECT_FLOAT_EQ(
			mocca::anim::sample(
				mocca::anim::presets::cubic::OvershootOut,
				1.5F
			),
			1.0F
		);
	}

	TEST(AnimationMath, FunctionEasing)
	{
		mocca::anim::AnimatedValue<float> value;
		value.Jump(0.0F);
		value.Start(
			1.0F,
			1.0F,
			mocca::anim::EasingFn([](float t) -> float { return t * t; })
		);
		value.Advance(0.5F);
		EXPECT_FLOAT_EQ(value.Value, 0.25F);
		EXPECT_TRUE(value.Active);
		value.Advance(0.5F);
		EXPECT_FLOAT_EQ(value.Value, 1.0F);
		EXPECT_FALSE(value.Active);
	}

	TEST(TimelineMath, KeyframeMidpointsAndTimes)
	{
		mocca::anim::Track<float> track;
		track.Keyframes = {0.0F, 100.0F, 0.0F};
		track.Times = {0.0F, 0.25F, 1.0F};
		track.Duration = 1.0F;
		track.Options.Easing = mocca::anim::presets::cubic::Linear;
		track.Start(0.0F);
		EXPECT_TRUE(track.Active);
		EXPECT_FLOAT_EQ(track.Value, 0.0F);

		track.Advance(0.125F);
		EXPECT_NEAR(track.Value, 50.0F, 1e-3F);
		track.Advance(0.125F);
		EXPECT_NEAR(track.Value, 100.0F, 1e-3F);

		track.Advance(0.375F);
		EXPECT_NEAR(track.Value, 50.0F, 1e-3F);
		track.Advance(0.375F);
		EXPECT_NEAR(track.Value, 0.0F, 1e-3F);
		EXPECT_FALSE(track.Active);
		EXPECT_TRUE(track.Settled());

		mocca::anim::Track<float> even;
		even.Keyframes = {0.0F, 10.0F, 20.0F};
		even.Duration = 0.9F;
		even.Options.Easing = mocca::anim::presets::cubic::Linear;
		even.Start(0.0F);
		even.Advance(0.225F);
		EXPECT_NEAR(even.Value, 5.0F, 1e-3F);
		even.Advance(0.225F);
		EXPECT_NEAR(even.Value, 10.0F, 1e-3F);
		even.Advance(0.225F);
		EXPECT_NEAR(even.Value, 15.0F, 1e-3F);
		even.Advance(0.225F);
		EXPECT_NEAR(even.Value, 20.0F, 1e-3F);
		EXPECT_FALSE(even.Active);

		mocca::anim::Track<float> fast;
		fast.Keyframes = {0.0F, 10.0F};
		fast.Duration = 1.0F;
		fast.Options.Easing = mocca::anim::presets::cubic::Linear;
		fast.Start(0.0F);
		fast.Advance(0.05F, 2.0F);
		EXPECT_NEAR(fast.Value, 1.0F, 1e-3F);
	}

	TEST(TimelineMath, DelayAndRepeatDelay)
	{
		mocca::anim::Track<float> track;
		track.Keyframes = {0.0F, 10.0F};
		track.Duration = 0.2F;
		track.Options.Delay = 0.1F;
		track.Options.Repeat = 1;
		track.Options.RepeatDelay = 0.05F;
		track.Options.Easing = mocca::anim::presets::cubic::Linear;
		track.Start(0.0F);
		EXPECT_TRUE(track.Active);
		EXPECT_FLOAT_EQ(track.Value, 0.0F);

		auto step = [&](int n) -> void
		{
			for (int i = 0; i < n; ++i)
			{
				track.Advance(0.05F);
			}
		};

		step(1);
		EXPECT_NEAR(track.Value, 0.0F, 1e-4F);
		EXPECT_TRUE(track.Active);
		step(1);
		EXPECT_NEAR(track.Value, 0.0F, 1e-4F);
		step(1);
		EXPECT_NEAR(track.Value, 2.5F, 1e-3F);
		step(2);
		EXPECT_NEAR(track.Value, 7.5F, 1e-3F);
		step(1);
		EXPECT_NEAR(track.Value, 10.0F, 1e-4F);
		EXPECT_TRUE(track.Active);
		step(1);
		EXPECT_NEAR(track.Value, 0.0F, 1e-4F);
		step(1);
		EXPECT_NEAR(track.Value, 2.5F, 1e-3F);
		step(2);
		EXPECT_NEAR(track.Value, 7.5F, 1e-3F);
		step(1);
		EXPECT_NEAR(track.Value, 10.0F, 1e-4F);
		EXPECT_FALSE(track.Active);
	}

	TEST(TimelineMath, RepeatTypes)
	{
		using mocca::anim::RepeatType;
		auto makeTrack = [](RepeatType type) -> mocca::anim::Track<float>
		{
			mocca::anim::Track<float> track;
			track.Keyframes = {0.0F, 10.0F};
			track.Duration = 1.0F;
			track.Options.Repeat = 1;
			track.Options.RepeatType = type;
			track.Options.Easing = mocca::anim::EasingFn(
				[](float t) -> float { return t * t; }
			);
			track.Start(0.0F);
			return track;
		};

		auto loop = makeTrack(RepeatType::Loop);
		loop.Advance(1.0F);
		EXPECT_NEAR(loop.Value, 0.0F, 1e-4F);
		EXPECT_TRUE(loop.Active);
		loop.Advance(0.5F);
		EXPECT_NEAR(loop.Value, 2.5F, 1e-3F);
		loop.Advance(0.5F);
		EXPECT_NEAR(loop.Value, 10.0F, 1e-4F);
		EXPECT_FALSE(loop.Active);

		auto reverse = makeTrack(RepeatType::Reverse);
		reverse.Advance(1.0F);
		EXPECT_NEAR(reverse.Value, 10.0F, 1e-4F);
		reverse.Advance(0.25F);
		EXPECT_NEAR(reverse.Value, 5.625F, 1e-3F);
		reverse.Advance(0.25F);
		EXPECT_NEAR(reverse.Value, 2.5F, 1e-3F);
		reverse.Advance(0.5F);
		EXPECT_NEAR(reverse.Value, 0.0F, 1e-4F);
		EXPECT_FALSE(reverse.Active);

		auto mirror = makeTrack(RepeatType::Mirror);
		mirror.Advance(1.0F);
		EXPECT_NEAR(mirror.Value, 10.0F, 1e-4F);
		mirror.Advance(0.25F);
		EXPECT_NEAR(mirror.Value, 9.375F, 1e-3F);
		mirror.Advance(0.25F);
		EXPECT_NEAR(mirror.Value, 7.5F, 1e-3F);
		mirror.Advance(0.5F);
		EXPECT_NEAR(mirror.Value, 0.0F, 1e-4F);
		EXPECT_FALSE(mirror.Active);
	}

	TEST(TimelineMath, InfiniteRepeatStops)
	{
		mocca::anim::Track<float> track;
		track.Keyframes = {0.0F, 1.0F};
		track.Duration = 0.1F;
		track.Options.Repeat = -1;
		track.Options.Easing = mocca::anim::presets::cubic::Linear;
		track.Start(0.0F);
		track.Advance(1.0F, 1.0F);
		EXPECT_TRUE(track.Active);
		EXPECT_FALSE(track.Settled());
		EXPECT_GT(track.Iteration, 0);
		EXPECT_GE(track.Value, 0.0F);
		EXPECT_LE(track.Value, 1.0F);

		float held = track.Value;
		track.Stop();
		EXPECT_TRUE(track.Settled());
		EXPECT_FALSE(track.Active);
		track.Advance(0.1F);
		EXPECT_FLOAT_EQ(track.Value, held);
	}

	TEST(TimelineMath, PerSegmentEasings)
	{
		mocca::anim::Track<float> track;
		track.Keyframes = {0.0F, 10.0F, 0.0F};
		track.Duration = 1.0F;
		track.SegmentEasings = {
			mocca::anim::presets::cubic::Linear,
			mocca::anim::EasingFn([](float t) -> float { return t * t; }),
		};
		track.Start(0.0F);
		track.Advance(0.25F);
		EXPECT_NEAR(track.Value, 5.0F, 1e-3F);
		track.Advance(0.25F);
		EXPECT_NEAR(track.Value, 10.0F, 1e-3F);
		track.Advance(0.25F);
		EXPECT_NEAR(track.Value, 7.5F, 1e-3F);
	}

	TEST(TimelineMath, SpringSegmentsCarryVelocity)
	{
		mocca::anim::Track<float> track;
		track.Keyframes = {0.0F, 1.0F, 2.0F};
		track.Duration = 1.0F;
		track.SegmentEasings = {
			mocca::anim::spring(100.0F, 5.0F, 1.0F),
			mocca::anim::spring(100.0F, 5.0F, 1.0F),
		};
		track.Options.RestDelta = 0.05F;
		track.Options.RestSpeed = 10.0F;
		track.Start(0.0F);

		bool crossedBoundary = false;
		float carried = 0.0F;
		for (int i = 0; i < 2000 && track.Active; ++i)
		{
			float before = track.Value;
			track.Advance(1.0F / 120.0F);
			if (!crossedBoundary && before < 1.0F && track.Value >= 1.0F)
			{
				crossedBoundary = true;
				carried = track.Spring.Velocity;
			}
		}
		EXPECT_TRUE(crossedBoundary);
		EXPECT_NE(std::abs(carried), 0.0F);
		EXPECT_FALSE(track.Active);
		EXPECT_NEAR(track.Value, 2.0F, 1e-3F);
	}

	TEST(TimelineMath, StaggerHelper)
	{
		EXPECT_FLOAT_EQ(mocca::anim::stagger(0, 0.05F), 0.0F);
		EXPECT_FLOAT_EQ(mocca::anim::stagger(3, 0.05F), 0.15F);
		EXPECT_FLOAT_EQ(mocca::anim::stagger(-1, 0.05F), 0.0F);
		EXPECT_FLOAT_EQ(mocca::anim::stagger(std::size_t{4}, 0.1F), 0.4F);
	}

	TEST(AnimationMath, InterpolatesTypes)
	{
		EXPECT_FLOAT_EQ(mocca::anim::lerp(0.0F, 10.0F, 0.5F), 5.0F);
		EXPECT_EQ(
			mocca::anim::interpolate(
				mocca::colors::Black,
				mocca::colors::Black,
				0.5F
			),
			mocca::colors::Black
		);
		EXPECT_EQ(
			mocca::anim::interpolate(
				mocca::styles::Length{0},
				mocca::styles::Length{10},
				1.0F
			),
			(mocca::styles::Length{10})
		);
	}

	TEST(AnimationMath, ColorClampsOvershoot)
	{
		const auto One = mocca::Color::MixOklab(
			mocca::colors::Transparent,
			mocca::colors::Red,
			1.0
		);
		const auto Zero = mocca::Color::MixOklab(
			mocca::colors::Transparent,
			mocca::colors::Red,
			0.0
		);

		EXPECT_EQ(
			mocca::anim::interpolate(
				mocca::colors::Transparent,
				mocca::colors::Red,
				1.5F
			),
			One
		);
		EXPECT_EQ(
			mocca::anim::interpolate(
				mocca::colors::Transparent,
				mocca::colors::Red,
				-0.5F
			),
			Zero
		);
		EXPECT_EQ(One.A, 255);
	}

	TEST(AnimationMath, LengthClamps)
	{
		EXPECT_EQ(
			mocca::anim::interpolate(
				mocca::styles::Length{10},
				mocca::styles::Length{20},
				-2.0F
			),
			(mocca::styles::Length{0})
		);
	}

	TEST(AnimationMath, SizingValueInterpolates)
	{
		using mocca::styles::Length;
		using mocca::styles::SizingValue;

		auto mid = mocca::anim::interpolate(
			SizingValue{Length{10}},
			SizingValue{Length{20}},
			0.5F
		);
		EXPECT_EQ(mid, (SizingValue{Length{15}}));

		auto early = mocca::anim::interpolate(
			SizingValue{uint8_t{0}},
			SizingValue{Length{20}},
			0.49F
		);
		EXPECT_EQ(early, (SizingValue{uint8_t{0}}));

		auto late = mocca::anim::interpolate(
			SizingValue{uint8_t{0}},
			SizingValue{Length{20}},
			0.5F
		);
		EXPECT_EQ(late, (SizingValue{Length{20}}));
	}

	TEST(AnimationMath, LeftDoesNotClamp)
	{
		using mocca::styles::Length;
		using mocca::styles::SizingValue;

		auto mid = mocca::anim::interpolateUnclamped(
			SizingValue{Length{-10}},
			SizingValue{Length{10}},
			0.5F
		);
		EXPECT_EQ(mid, (SizingValue{Length{0}}));

		auto quarter = mocca::anim::interpolateUnclamped(
			SizingValue{Length{-10}},
			SizingValue{Length{10}},
			0.25F
		);
		EXPECT_EQ(quarter, (SizingValue{Length{-5}}));
	}

	TEST_F(AnimationTest, TransitionNamesLayoutProperty)
	{
		using namespace mocca::styles;

		StyleList style{
			Transition(StyleProperty::FlexDirection, 0.2F),
		};

		const StyleEntry* entry = style.Find(StyleProperty::Transition);
		ASSERT_NE(entry, nullptr);

		const auto& specs = mocca::styles::detail::resolveTransition(
								entry->Payload.Handle
		)
								.Specs;
		ASSERT_EQ(specs.size(), 1U);
		EXPECT_TRUE(specs[0].Props.Test(StyleProperty::FlexDirection));
		EXPECT_TRUE(specs[0].Props.Intersects(PropertySet::LayoutAffecting()));
	}

	TEST(AnimationMath, FadesAlphaWithoutDarkening)
	{
		auto fromTransparent = mocca::anim::interpolate(
			mocca::colors::Transparent,
			mocca::colors::Red,
			0.5F
		);
		EXPECT_EQ(fromTransparent.R, 255);
		EXPECT_EQ(fromTransparent.G, 0);
		EXPECT_EQ(fromTransparent.B, 0);
		EXPECT_EQ(fromTransparent.A, 128);

		auto toTransparent = mocca::anim::interpolate(
			mocca::colors::Red,
			mocca::colors::Transparent,
			0.5F
		);
		EXPECT_EQ(toTransparent.R, 255);
		EXPECT_EQ(toTransparent.G, 0);
		EXPECT_EQ(toTransparent.B, 0);
		EXPECT_EQ(toTransparent.A, 128);

		auto partial = mocca::anim::interpolate(
			mocca::colors::Transparent,
			mocca::Color{0, 0, 255, 100},
			0.5F
		);
		EXPECT_EQ(partial.R, 0);
		EXPECT_EQ(partial.G, 0);
		EXPECT_EQ(partial.B, 255);
		EXPECT_EQ(partial.A, 50);
	}

	TEST_F(AnimationTest, MergesPerPropertyTransitionSpecs)
	{
		using namespace mocca::styles;

		StyleList style{
			Transition(
				StyleProperty::BackgroundColor,
				0.2F,
				mocca::anim::presets::cubic::Linear
			),
			Transition(
				StyleProperty::BorderColor,
				0.4F,
				mocca::anim::presets::cubic::Linear
			),
		};

		const StyleEntry* entry = style.Find(StyleProperty::Transition);
		ASSERT_NE(entry, nullptr);

		const auto& specs = mocca::styles::detail::resolveTransition(
								entry->Payload.Handle
		)
								.Specs;
		ASSERT_EQ(specs.size(), 2U);
		EXPECT_TRUE(specs[0].Props.Test(StyleProperty::BackgroundColor));
		EXPECT_TRUE(specs[1].Props.Test(StyleProperty::BorderColor));
		EXPECT_FLOAT_EQ(specs[0].Duration, 0.2F);
		EXPECT_FLOAT_EQ(specs[1].Duration, 0.4F);
	}

	namespace
	{
		std::optional<mocca::StateSetter<bool>> perPropToggler;
	}

	TEST_F(AnimationTest, PerPropertyTransitionsUseOwnTiming)
	{
		perPropToggler.reset();

		auto* s = AddSurface(
			{.Width = 40, .Height = 40, .Title = "per-property"},
			[]() -> mocca::Element
			{
				using namespace mocca::styles;
				auto [on, setOn] = mocca::useState(false);
				if (!perPropToggler)
				{
					perPropToggler.emplace(setOn);
				}

				return mocca::box(
					mocca::BoxDescriptor{
						.Style = {
							Width(px(40)),
							Height(px(40)),
							Border(px(6)),
							BackgroundColor(
								on ? mocca::colors::Red
								   : mocca::colors::Transparent
							),
							BorderColor(
								on ? mocca::colors::Blue
								   : mocca::colors::Transparent
							),
							Transition(
								StyleProperty::BackgroundColor,
								ms(100),
								mocca::anim::presets::cubic::Linear
							),
							Transition(
								StyleProperty::BorderColor,
								ms(400),
								mocca::anim::presets::cubic::Linear
							),
						},
					}
				);
			}
		);

		Tick();
		EXPECT_EQ(firstFillColor(commandsOf(*s)), mocca::colors::Transparent);
		EXPECT_EQ(firstBorderColor(commandsOf(*s)), mocca::colors::Transparent);

		(*perPropToggler)(true);
		Tick(0.05, 1);

		auto midFill = firstFillColor(commandsOf(*s));
		auto midBorder = firstBorderColor(commandsOf(*s));
		EXPECT_EQ(midFill.R, 255);
		EXPECT_EQ(midFill.G, 0);
		EXPECT_EQ(midFill.B, 0);
		EXPECT_GT(midFill.A, midBorder.A);
		EXPECT_GT(midFill.A, 0);
		EXPECT_GT(midBorder.A, 0);

		Tick(0.05, 8);
		EXPECT_EQ(firstFillColor(commandsOf(*s)), mocca::colors::Red);
		EXPECT_EQ(firstBorderColor(commandsOf(*s)), mocca::colors::Blue);
	}

	namespace
	{
		std::optional<mocca::StateSetter<bool>> animOn;
		float animLast = -1.0F;
		int animRenders = 0;

		auto AnimComponent(mocca::anim::Curve curve, float duration)
			-> mocca::Element
		{
			auto [on, setOn] = mocca::useState(false);
			if (!animOn)
			{
				animOn.emplace(setOn);
			}

			auto [value, setValue] =
				mocca::useAnimation(on ? 1.0F : 0.0F, curve, duration);
			(void)setValue;
			animLast = value;
			animRenders++;
			return box(50, 50);
		}
	}

	TEST_F(AnimationTest, HookAnimates)
	{
		animOn.reset();
		animLast = -1.0F;

		auto* s = AddSurface(
			{.Width = 50, .Height = 50, .Title = "hook"},
			[]() -> mocca::Element
			{ return AnimComponent(mocca::anim::presets::cubic::InOut, 0.16F); }
		);
		(void)s;

		Tick();
		EXPECT_FLOAT_EQ(animLast, 0.0F);

		(*animOn)(true);
		Tick(0.016, 3);
		EXPECT_GT(animLast, 0.0F);
		EXPECT_LT(animLast, 1.0F);

		Tick(0.016, 40);
		EXPECT_FLOAT_EQ(animLast, 1.0F);
	}

	TEST_F(AnimationTest, StopsRenderingWhenSettled)
	{
		animOn.reset();
		animRenders = 0;

		auto* s = AddSurface(
			{.Width = 50, .Height = 50, .Title = "settle"},
			[]() -> mocca::Element
			{ return AnimComponent(mocca::anim::presets::cubic::Linear, 0.1F); }
		);
		(void)s;

		Tick();
		(*animOn)(true);
		Tick(0.016, 60);

		int settled = animRenders;
		Tick(0.016, 30);

		EXPECT_EQ(animRenders, settled);
		EXPECT_FALSE(Saw("effects have set state"));
	}

	TEST_F(AnimationTest, SpringNotWarning)
	{
		animOn.reset();
		animLast = -1.0F;

		auto* s = AddSurface(
			{.Width = 50, .Height = 50, .Title = "spring"},
			[]() -> mocca::Element
			{ return AnimComponent(mocca::anim::spring(200.0F, 18.0F), 0.2F); }
		);
		(void)s;

		Tick();
		(*animOn)(true);
		Tick(0.016, 60);

		EXPECT_NEAR(animLast, 1.0F, 1e-2F);
		EXPECT_FALSE(Saw("effects have set state"));
	}

	namespace
	{
		std::optional<mocca::StateSetter<bool>> animToggler;

		auto TransitionComponent(bool withTransition) -> mocca::Element
		{
			using namespace mocca::styles;
			auto [on, setOn] = mocca::useState(false);
			if (!animToggler)
			{
				animToggler.emplace(setOn);
			}

			StyleList style{
				Width(px(40)),
				Height(px(40)),
				BackgroundColor(
					on ? mocca::colors::Red : mocca::colors::Transparent
				),
			};
			if (withTransition)
			{
				style.Add(Transition(
					mocca::styles::StyleProperty::BackgroundColor,
					mocca::styles::ms(100),
					mocca::anim::presets::cubic::Linear
				));
			}
			return mocca::box(mocca::BoxDescriptor{.Style = std::move(style)});
		}
	}

	TEST_F(AnimationTest, StyleTransitionEasesColor)
	{
		animToggler.reset();

		auto* s = AddSurface(
			{.Width = 40, .Height = 40, .Title = "transition"},
			[]() -> mocca::Element { return TransitionComponent(true); }
		);

		Tick();
		EXPECT_EQ(firstFillColor(commandsOf(*s)), mocca::colors::Transparent);

		(*animToggler)(true);
		Tick(0.05, 1);
		(*animToggler)(true);

		auto mid = firstFillColor(commandsOf(*s));
		EXPECT_NE(mid, mocca::colors::Transparent);
		EXPECT_NE(mid, mocca::colors::Red);

		Tick(0.05, 4);
		EXPECT_EQ(firstFillColor(commandsOf(*s)), mocca::colors::Red);
	}

	TEST_F(AnimationTest, StyleTransitionTranslate)
	{
		std::optional<mocca::StateSetter<bool>> setOnOuter;

		auto* s = AddSurface(
			{.Width = 200, .Height = 100, .Title = "transform-transition"},
			[&]() -> mocca::Element
			{
				using namespace mocca::styles;
				auto [on, setOn] = mocca::useState(false);
				if (!setOnOuter)
				{
					setOnOuter.emplace(setOn);
				}

				return mocca::box(
					mocca::BoxDescriptor{
						.Style = {
							Width(px(40)),
							Height(px(40)),
							Translate(
								Vector2Length{
									.X = px(on ? 100.0F : 0.0F),
									.Y = px(0),
								}
							),
							Transition(
								StyleProperty::Translate,
								ms(100),
								mocca::anim::presets::cubic::Linear
							),
						},
					}
				);
			}
		);

		Tick();
		EXPECT_EQ(firstConcat(commandsOf(*s)), nullptr);

		(*setOnOuter)(true);
		Tick(0.05, 1);

		const auto* mid = firstConcat(commandsOf(*s));
		ASSERT_NE(mid, nullptr);
		EXPECT_GT(mid->Matrix.M[2], 0.0F);
		EXPECT_LT(mid->Matrix.M[2], 100.0F);

		Tick(0.05, 4);
		const auto* end = firstConcat(commandsOf(*s));
		ASSERT_NE(end, nullptr);
		EXPECT_FLOAT_EQ(end->Matrix.M[2], 100.0F);
	}

	TEST_F(AnimationTest, SpringRetargetKeepsMomentum)
	{
		std::optional<mocca::StateSetter<bool>> setOnOuter;

		auto* s = AddSurface(
			{.Width = 200, .Height = 100, .Title = "spring-retarget"},
			[&]() -> mocca::Element
			{
				using namespace mocca::styles;
				auto [on, setOn] = mocca::useState(false);
				if (!setOnOuter)
				{
					setOnOuter.emplace(setOn);
				}

				return mocca::box(
					mocca::BoxDescriptor{
						.Style = {
							Width(px(40)),
							Height(px(40)),
							Translate(
								Vector2Length{
									.X = px(on ? 100.0F : 0.0F),
									.Y = px(0),
								}
							),
							Transition(
								StyleProperty::Translate,
								mocca::anim::spring(100.0F, 6.0F, 1.0F)
							),
						},
					}
				);
			}
		);

		Tick();
		(*setOnOuter)(true);
		Tick(0.016, 6);

		const auto* mid = firstConcat(commandsOf(*s));
		ASSERT_NE(mid, nullptr);
		float before = mid->Matrix.M[2];
		EXPECT_GT(before, 0.0F);
		EXPECT_LT(before, 100.0F);

		(*setOnOuter)(false);
		Tick(0.016, 1);

		const auto* after = firstConcat(commandsOf(*s));
		ASSERT_NE(after, nullptr);
		EXPECT_GT(after->Matrix.M[2], before);
	}

	TEST_F(AnimationTest, SpringColorSettles)
	{
		animToggler.reset();

		auto* s = AddSurface(
			{.Width = 40, .Height = 40, .Title = "springcolor"},
			[]() -> mocca::Element
			{
				using namespace mocca::styles;
				auto [on, setOn] = mocca::useState(false);
				if (!animToggler)
				{
					animToggler.emplace(setOn);
				}

				return mocca::box(
					mocca::BoxDescriptor{
						.Style = {
							Width(px(40)),
							Height(px(40)),
							BackgroundColor(
								on ? mocca::colors::Red
								   : mocca::colors::Transparent
							),
							Transition(
								StyleProperty::BackgroundColor,
								mocca::anim::spring(200.0F, 18.0F)
							),
						},
					}
				);
			}
		);

		Tick();
		(*animToggler)(true);
		Tick(0.016, 160);

		EXPECT_EQ(firstFillColor(commandsOf(*s)), mocca::colors::Red);
	}

	TEST_F(AnimationTest, NoAnimColorSnaps)
	{
		animToggler.reset();

		auto* s = AddSurface(
			{.Width = 40, .Height = 40, .Title = "snap"},
			[]() -> mocca::Element { return TransitionComponent(false); }
		);

		Tick();
		(*animToggler)(true);
		Tick();

		EXPECT_EQ(firstFillColor(commandsOf(*s)), mocca::colors::Red);
	}

	TEST_F(AnimationTest, StyleTransitionDelay)
	{
		std::optional<mocca::StateSetter<bool>> setOnOuter;

		auto* s = AddSurface(
			{.Width = 200, .Height = 100, .Title = "delay"},
			[&]() -> mocca::Element
			{
				using namespace mocca::styles;
				auto [on, setOn] = mocca::useState(false);
				if (!setOnOuter)
				{
					setOnOuter.emplace(setOn);
				}

				return mocca::box({
					.Style = {
						Width(px(40)),
						Height(px(40)),
						Translate({
							.X = px(on ? 100.0F : 0.0F),
							.Y = px(0),
						}),
						Transition(
							StyleProperty::Translate,
							0.2F,
							mocca::anim::presets::cubic::Linear,
							0.1F
						),
					},
				});
			}
		);

		Tick();
		EXPECT_EQ(firstConcat(commandsOf(*s)), nullptr);

		(*setOnOuter)(true);
		Tick(0.05F, 1);
		EXPECT_EQ(firstConcat(commandsOf(*s)), nullptr);
		Tick(0.02F, 1);
		EXPECT_EQ(firstConcat(commandsOf(*s)), nullptr);
		Tick(0.05F, 1);
		const auto* moving = firstConcat(commandsOf(*s));
		ASSERT_NE(moving, nullptr);
		EXPECT_NEAR(moving->Matrix.M[2], 10.0F, 0.5F);

		Tick(0.2F, 1);
		const auto* end = firstConcat(commandsOf(*s));
		ASSERT_NE(end, nullptr);
		EXPECT_FLOAT_EQ(end->Matrix.M[2], 100.0F);
	}

	TEST_F(AnimationTest, StyleTransitionRepeatMirror)
	{
		std::optional<mocca::StateSetter<bool>> setOnOuter;

		auto* s = AddSurface(
			{.Width = 200, .Height = 100, .Title = "repeat-mirror"},
			[&]() -> mocca::Element
			{
				using namespace mocca::styles;
				auto [on, setOn] = mocca::useState(false);
				if (!setOnOuter)
				{
					setOnOuter.emplace(setOn);
				}

				return mocca::box(
					mocca::BoxDescriptor{
						.Style = {
							Width(px(40)),
							Height(px(40)),
							Translate({
								.X = px(on ? 100.0F : 0.0F),
								.Y = px(0),
							}),
							Transition(
								StyleProperty::Translate,
								0.2F,
								mocca::anim::presets::cubic::Linear,
								0.0F,
								1,
								mocca::anim::RepeatType::Mirror
							),
						},
					}
				);
			}
		);

		Tick();
		(*setOnOuter)(true);
		Tick(0.1F, 1);
		{
			const auto* mid = firstConcat(commandsOf(*s));
			ASSERT_NE(mid, nullptr);
			EXPECT_NEAR(mid->Matrix.M[2], 50.0F, 0.5F);
		}
		Tick(0.1F, 1);
		{
			const auto* boundary = firstConcat(commandsOf(*s));
			ASSERT_NE(boundary, nullptr);
			EXPECT_NEAR(boundary->Matrix.M[2], 100.0F, 0.5F);
		}
		Tick(0.05F, 1);
		{
			const auto* back = firstConcat(commandsOf(*s));
			ASSERT_NE(back, nullptr);
			EXPECT_NEAR(back->Matrix.M[2], 75.0F, 0.5F);
		}
		Tick(0.2F, 1);
		if (const auto* end = firstConcat(commandsOf(*s)); end != nullptr)
		{
			EXPECT_NEAR(end->Matrix.M[2], 0.0F, 0.5F);
		}
	}

	TEST_F(AnimationTest, StyleTransitionRetargetCancelsDelay)
	{
		std::optional<mocca::StateSetter<int>> setStageOuter;

		auto* s = AddSurface(
			{.Width = 200, .Height = 100, .Title = "retarget-delay"},
			[&]() -> mocca::Element
			{
				using namespace mocca::styles;
				auto [stage, setStage] = mocca::useState(0);
				if (!setStageOuter)
				{
					setStageOuter.emplace(setStage);
				}

				return mocca::box({
					.Style = {
						Width(px(40)),
						Height(px(40)),
						Translate({
							.X =
								px(stage == 1	? 100.0F
								   : stage == 2 ? 50.0F
												: 0.0F),
							.Y = px(0),
						}),
						Transition(
							StyleProperty::Translate,
							0.2F,
							mocca::anim::presets::cubic::Linear,
							0.1F
						),
					},
				});
			}
		);

		Tick();
		(*setStageOuter)(1);
		Tick(0.05F, 1);
		EXPECT_EQ(firstConcat(commandsOf(*s)), nullptr);

		(*setStageOuter)(2);
		Tick(0.06F, 1);
		EXPECT_EQ(firstConcat(commandsOf(*s)), nullptr);

		Tick(0.05F, 1);
		const auto* moving = firstConcat(commandsOf(*s));
		ASSERT_NE(moving, nullptr);
		EXPECT_NEAR(moving->Matrix.M[2], 2.5F, 0.5F);
	}

	TEST_F(AnimationTest, StyleTransitionEmitsCompleteEvent)
	{
		struct Recorder
		{
			int Count = 0;
			mocca::styles::StyleProperty Prop =
				mocca::styles::StyleProperty::None;
			std::uint64_t Seq = 0;
		};
		Recorder rec;
		std::optional<mocca::StateSetter<bool>> setOnOuter;

		auto* s = AddSurface(
			{.Width = 100, .Height = 100, .Title = "complete-event"},
			[&]() -> mocca::Element
			{
				using namespace mocca::styles;
				auto [on, setOn] = mocca::useState(false);
				if (!setOnOuter)
				{
					setOnOuter.emplace(setOn);
				}

				return mocca::box(
					mocca::BoxDescriptor{
						.Style =
							{
								Width(px(40)),
								Height(px(40)),
								Translate({
									.X = px(on ? 50.0F : 0.0F),
									.Y = px(0),
								}),
								Transition(
									StyleProperty::Translate,
									0.1F,
									mocca::anim::presets::cubic::Linear
								),
							},
						.Events = {
							mocca::on(
								mocca::events::TransitionComplete,
								[&rec](mocca::TransitionEvent& ev) -> void
								{
									rec.Count++;
									rec.Prop = ev.Property;
									rec.Seq = ev.Sequence;
								}
							),
						},
					}
				);
			}
		);
		(void)s;

		Tick();
		(*setOnOuter)(true);
		Tick(0.05F, 1);
		EXPECT_EQ(rec.Count, 0);
		Tick(0.1F, 1);
		EXPECT_EQ(rec.Count, 1);
		EXPECT_EQ(rec.Prop, mocca::styles::StyleProperty::Translate);
		EXPECT_GT(rec.Seq, 0U);
		std::uint64_t firstSeq = rec.Seq;

		(*setOnOuter)(false);
		Tick(0.2F, 1);
		EXPECT_EQ(rec.Count, 2);
		EXPECT_GT(rec.Seq, firstSeq);
	}

	struct HookOptionsProbe
	{
		float Value = -1.0F;
		int Completes = 0;
		std::optional<mocca::StateSetter<float>> SetTarget;
	};
	HookOptionsProbe hookOpts;

	auto optionsComponent() -> mocca::Element
	{
		auto [target, setTarget] = mocca::useState(0.0F);
		if (!hookOpts.SetTarget)
		{
			hookOpts.SetTarget.emplace(setTarget);
		}
		mocca::AnimationOptions opts;
		opts.Curve = mocca::anim::presets::cubic::Linear;
		opts.Duration = 0.1F;
		opts.Delay = 0.05F;
		opts.Repeat = 1;
		opts.RepeatType = mocca::anim::RepeatType::Mirror;
		opts.OnComplete = []() -> void { hookOpts.Completes++; };
		auto [value, control] = mocca::useAnimation(target, opts);
		(void)control;
		hookOpts.Value = value;
		return box(50, 50);
	}

	struct HookRetargetProbe
	{
		float Value = -1.0F;
		std::optional<mocca::StateSetter<float>> SetTarget;
	};
	HookRetargetProbe hookRetarget;

	auto retargetComponent() -> mocca::Element
	{
		auto [target, setTarget] = mocca::useState(0.0F);
		if (!hookRetarget.SetTarget)
		{
			hookRetarget.SetTarget.emplace(setTarget);
		}
		mocca::AnimationOptions opts;
		opts.Curve = mocca::anim::presets::cubic::Linear;
		opts.Duration = 0.1F;
		opts.Delay = 0.1F;
		auto [value, control] = mocca::useAnimation(target, opts);
		(void)control;
		hookRetarget.Value = value;
		return box(50, 50);
	}

	struct KeyframesProbe
	{
		float Value = -1.0F;
		std::optional<mocca::AnimationControl<float>> Control;
	};
	KeyframesProbe kfProbe;

	auto keyframesComponent() -> mocca::Element
	{
		mocca::anim::Track<float> track;
		track.Keyframes = {0.0F, 10.0F, 0.0F};
		track.Duration = 0.2F;
		track.Options.Easing = mocca::anim::presets::cubic::Linear;
		auto [value, control] = mocca::useKeyframes(track);
		kfProbe.Value = value;
		kfProbe.Control = control;
		return box(50, 50);
	}

	TEST_F(AnimationTest, HookAnimationOptions)
	{
		hookOpts = {};
		auto* s = AddSurface(
			{.Width = 50, .Height = 50, .Title = "hook-options"},
			[]() -> mocca::Element { return optionsComponent(); }
		);
		(void)s;

		Tick();
		EXPECT_FLOAT_EQ(hookOpts.Value, 0.0F);

		(*hookOpts.SetTarget)(1.0F);
		Tick(0.0F, 1);
		EXPECT_NEAR(hookOpts.Value, 0.0F, 1e-4F);
		Tick(0.03F, 1);
		EXPECT_NEAR(hookOpts.Value, 0.0F, 1e-4F);
		Tick(0.03F, 1);
		EXPECT_NEAR(hookOpts.Value, 0.1F, 2e-2F);
		Tick(0.05F, 1);
		EXPECT_NEAR(hookOpts.Value, 0.6F, 2e-2F);
		EXPECT_EQ(hookOpts.Completes, 0);
		Tick(0.1F, 1);
		EXPECT_NEAR(hookOpts.Value, 0.4F, 2e-2F);
		Tick(0.2F, 1);
		EXPECT_NEAR(hookOpts.Value, 0.0F, 1e-3F);
		EXPECT_EQ(hookOpts.Completes, 1);
		Tick(0.2F, 1);
		EXPECT_EQ(hookOpts.Completes, 1);
	}

	TEST_F(AnimationTest, HookRetargetCancelsDelay)
	{
		hookRetarget = {};
		auto* s = AddSurface(
			{.Width = 50, .Height = 50, .Title = "hook-retarget-delay"},
			[]() -> mocca::Element { return retargetComponent(); }
		);
		(void)s;

		Tick();
		EXPECT_FLOAT_EQ(hookRetarget.Value, 0.0F);

		(*hookRetarget.SetTarget)(1.0F);
		Tick(0.0F, 1);
		Tick(0.06F, 1);
		EXPECT_FLOAT_EQ(hookRetarget.Value, 0.0F);

		(*hookRetarget.SetTarget)(0.5F);
		Tick(0.0F, 1);
		Tick(0.06F, 1);
		EXPECT_FLOAT_EQ(hookRetarget.Value, 0.0F);

		Tick(0.06F, 1);
		EXPECT_NEAR(hookRetarget.Value, 0.1F, 2e-2F);
		Tick(0.1F, 1);
		EXPECT_NEAR(hookRetarget.Value, 0.5F, 1e-3F);
	}

	TEST_F(AnimationTest, HookKeyframesControl)
	{
		kfProbe = {};
		auto* s = AddSurface(
			{.Width = 50, .Height = 50, .Title = "keyframes-hook"},
			[]() -> mocca::Element { return keyframesComponent(); }
		);
		(void)s;

		Tick();
		EXPECT_FLOAT_EQ(kfProbe.Value, 0.0F);
		ASSERT_TRUE(kfProbe.Control.has_value());
		EXPECT_TRUE(kfProbe.Control->IsActive());

		Tick(0.1F, 1);
		EXPECT_NEAR(kfProbe.Value, 10.0F, 1e-3F);
		Tick(0.05F, 1);
		EXPECT_NEAR(kfProbe.Value, 5.0F, 1e-3F);

		kfProbe.Control->Stop();
		EXPECT_FALSE(kfProbe.Control->IsActive());
		Tick(0.1F, 1);
		EXPECT_NEAR(kfProbe.Value, 5.0F, 1e-3F);

		kfProbe.Control->Jump(3.0F);
		Tick(0.01F, 1);
		EXPECT_FLOAT_EQ(kfProbe.Value, 3.0F);
		EXPECT_FALSE(kfProbe.Control->IsActive());
	}

	TEST_F(AnimationTest, StyleTransitionStaggerOffsetsList)
	{
		std::optional<mocca::StateSetter<bool>> setOnOuter;
		auto* s = AddSurface(
			{.Width = 200, .Height = 120, .Title = "stagger-list"},
			[&]() -> mocca::Element
			{
				using namespace mocca::styles;
				auto [on, setOn] = mocca::useState(false);
				if (!setOnOuter)
				{
					setOnOuter.emplace(setOn);
				}

				std::vector<mocca::Element> items;
				items.reserve(3);

				for (int i = 0; i < 3; ++i)
				{
					items.push_back(
						mocca::box({
							.Key = mocca::ElementKey(300 + i),
							.Style = {
								Width(px(40)),
								Height(px(20)),
								FlexShrink(0.0F),
								Translate({
									.X = px(on ? 100.0F : 0.0F),
									.Y = px(0),
								}),
								Transition(
									StyleProperty::Translate,
									0.2F,
									mocca::anim::presets::cubic::Linear,
									mocca::anim::stagger(i, 0.1F)
								),
							},
						})
					);
				}

				return mocca::box({
					.Style =
						{
							Width(px(200)),
							Height(px(120)),
							FlexDirection(FlexDirections::Column),
						},
					.Children = std::move(items),
				});
			}
		);

		Tick();
		(*setOnOuter)(true);
		Tick(0.15F, 1);

		std::vector<float> mid;
		for (const auto& cmd : commandsOf(*s))
		{
			if (const auto* concat =
					std::get_if<mocca::gfx::cmds::ConcatCmd>(&cmd))
			{
				if (concat->Matrix.M[2] > 0.0F)
				{
					mid.push_back(concat->Matrix.M[2]);
				}
			}
		}
		ASSERT_EQ(mid.size(), 2U);
		std::sort(mid.begin(), mid.end());
		EXPECT_NEAR(mid[0], 25.0F, 1.0F);
		EXPECT_NEAR(mid[1], 75.0F, 1.0F);

		Tick(0.3F, 1);
		int finished = 0;
		for (const auto& cmd : commandsOf(*s))
		{
			if (const auto* concat =
					std::get_if<mocca::gfx::cmds::ConcatCmd>(&cmd))
			{
				if (concat->Matrix.M[2] >= 99.0F)
				{
					finished++;
				}
			}
		}
		EXPECT_EQ(finished, 3);
	}

	TEST_F(AnimationTest, TransitionBeginCancelEndEvents)
	{
		struct Recorder
		{
			int Begins = 0;
			int Completes = 0;
			int Cancels = 0;
			std::uint64_t BeginSeq = 0;
			std::uint64_t CompleteSeq = 0;
			std::uint64_t CancelSeq = 0;
		};
		Recorder rec;
		std::optional<mocca::StateSetter<bool>> setOnOuter;

		auto* s = AddSurface(
			{.Width = 100, .Height = 100, .Title = "transition-events"},
			[&]() -> mocca::Element
			{
				using namespace mocca::styles;
				auto [on, setOn] = mocca::useState(false);
				if (!setOnOuter)
				{
					setOnOuter.emplace(setOn);
				}

				return mocca::box({
					.Style =
						{
							Width(px(40)),
							Height(px(40)),
							Translate({
								.X = px(on ? 50.0F : 0.0F),
								.Y = px(0),
							}),
							Transition(
								StyleProperty::Translate,
								0.2F,
								mocca::anim::presets::cubic::Linear
							),
						},
					.Events = {
						mocca::on(
							mocca::events::TransitionBegin,
							[&rec](mocca::TransitionEvent& ev) -> void
							{
								rec.Begins++;
								rec.BeginSeq = ev.Sequence;
							}
						),
						mocca::on(
							mocca::events::TransitionComplete,
							[&rec](mocca::TransitionEvent& ev) -> void
							{
								rec.Completes++;
								rec.CompleteSeq = ev.Sequence;
							}
						),
						mocca::on(
							mocca::events::TransitionCancel,
							[&rec](mocca::TransitionEvent& ev) -> void
							{
								rec.Cancels++;
								rec.CancelSeq = ev.Sequence;
							}
						),
					},
				});
			}
		);
		(void)s;

		Tick();
		(*setOnOuter)(true);
		Tick(0.05F, 1);
		EXPECT_EQ(rec.Begins, 1);
		EXPECT_EQ(rec.Completes, 0);
		EXPECT_EQ(rec.Cancels, 0);
		EXPECT_GT(rec.BeginSeq, 0U);
		std::uint64_t firstSeq = rec.BeginSeq;

		(*setOnOuter)(false);
		Tick(0.01F, 1);
		EXPECT_EQ(rec.Cancels, 1);
		EXPECT_EQ(rec.CancelSeq, firstSeq);
		EXPECT_EQ(rec.Begins, 2);
		EXPECT_NE(rec.BeginSeq, firstSeq);
		EXPECT_EQ(rec.Completes, 0);
		std::uint64_t secondSeq = rec.BeginSeq;

		Tick(0.25F, 1);
		EXPECT_EQ(rec.Completes, 1);
		EXPECT_EQ(rec.CompleteSeq, secondSeq);
		EXPECT_EQ(rec.Cancels, 1);
	}

	TEST_F(AnimationTest, TransitionEndHelperOnNodeRef)
	{
		mocca::NodeRef target;
		std::optional<mocca::StateSetter<bool>> setOnOuter;
		int translateEnds = 0;
		int scaleEnds = 0;
		mocca::styles::StyleProperty endProp =
			mocca::styles::StyleProperty::None;
		std::uint64_t endSeq = 0;

		auto* s = AddSurface(
			{.Width = 100, .Height = 100, .Title = "transition-end-helper"},
			[&]() -> mocca::Element
			{
				using namespace mocca::styles;
				auto [on, setOn] = mocca::useState(false);
				if (!setOnOuter)
				{
					setOnOuter.emplace(setOn);
				}

				return mocca::box({
					.Style =
						{
							Width(px(40)),
							Height(px(40)),
							Translate({
								.X = px(on ? 50.0F : 0.0F),
								.Y = px(0),
							}),
							Transition(
								StyleProperty::Translate,
								0.1F,
								mocca::anim::presets::cubic::Linear
							),
						},
					.Ref = &target,
				});
			}
		);
		(void)s;
		Tick();
		ASSERT_TRUE(target.Valid());

		target.OnTransitionEnd(
			mocca::styles::StyleProperty::Translate,
			[&](const mocca::TransitionEvent& ev) -> void
			{
				translateEnds++;
				endProp = ev.Property;
				endSeq = ev.Sequence;
			}
		);
		target.OnTransitionEnd(
			mocca::styles::StyleProperty::Scale,
			[&](const mocca::TransitionEvent&) -> void { scaleEnds++; }
		);

		(*setOnOuter)(true);
		Tick(0.05F, 1);
		EXPECT_EQ(translateEnds, 0);
		Tick(0.1F, 1);
		EXPECT_EQ(translateEnds, 1);
		EXPECT_EQ(scaleEnds, 0);
		EXPECT_EQ(endProp, mocca::styles::StyleProperty::Translate);
		EXPECT_GT(endSeq, 0U);
	}

	TEST_F(AnimationTest, ReducedMotionSnapsTransitions)
	{
		EXPECT_NE(mocca::Application::main, nullptr);
		mocca::Application::main->SetReducedMotion(true);

		struct Recorder
		{
			int Begins = 0;
			int Completes = 0;
			int Cancels = 0;
			std::uint64_t BeginSeq = 0;
			std::uint64_t CompleteSeq = 0;
		};
		Recorder rec;
		std::optional<mocca::StateSetter<bool>> setOnOuter;

		auto* s = AddSurface(
			{.Width = 100, .Height = 100, .Title = "reduced-style"},
			[&]() -> mocca::Element
			{
				using namespace mocca::styles;
				auto [on, setOn] = mocca::useState(false);
				if (!setOnOuter)
				{
					setOnOuter.emplace(setOn);
				}

				return mocca::box({
					.Style =
						{
							Width(px(40)),
							Height(px(40)),
							Translate({
								.X = px(on ? 50.0F : 0.0F),
								.Y = px(0),
							}),
							Transition(
								StyleProperty::Translate,
								0.2F,
								mocca::anim::presets::cubic::Linear
							),
						},
					.Events = {
						mocca::on(
							mocca::events::TransitionBegin,
							[&rec](mocca::TransitionEvent& ev) -> void
							{
								rec.Begins++;
								rec.BeginSeq = ev.Sequence;
							}
						),
						mocca::on(
							mocca::events::TransitionComplete,
							[&rec](mocca::TransitionEvent& ev) -> void
							{
								rec.Completes++;
								rec.CompleteSeq = ev.Sequence;
							}
						),
						mocca::on(
							mocca::events::TransitionCancel,
							[&](mocca::TransitionEvent&) -> void
							{ rec.Cancels++; }
						),
					},
				});
			}
		);

		Tick();
		(*setOnOuter)(true);
		Tick(0.016F, 1);
		const auto* concat = firstConcat(commandsOf(*s));
		ASSERT_NE(concat, nullptr);
		EXPECT_FLOAT_EQ(concat->Matrix.M[2], 50.0F);
		EXPECT_EQ(rec.Begins, 1);
		EXPECT_EQ(rec.Completes, 1);
		EXPECT_EQ(rec.Cancels, 0);
		EXPECT_EQ(rec.BeginSeq, rec.CompleteSeq);

		mocca::Application::main->SetReducedMotion(false);
	}

	TEST_F(AnimationTest, ReducedMotionForceMotionOverride)
	{
		mocca::Application::main->SetReducedMotion(true);
		std::optional<mocca::StateSetter<bool>> setOnOuter;

		auto* s = AddSurface(
			{.Width = 100, .Height = 100, .Title = "reduced-override"},
			[&]() -> mocca::Element
			{
				using namespace mocca::styles;
				auto [on, setOn] = mocca::useState(false);
				if (!setOnOuter)
				{
					setOnOuter.emplace(setOn);
				}

				return mocca::box({
					.Style = {
						Width(px(40)),
						Height(px(40)),
						Translate({
							.X = px(on ? 50.0F : 0.0F),
							.Y = px(0),
						}),
						Transition(
							StyleProperty::Translate,
							0.2F,
							mocca::anim::presets::cubic::Linear,
							0.0F,
							0,
							mocca::anim::RepeatType::Loop,
							0.0F,
							true
						),
					},
				});
			}
		);

		Tick();
		(*setOnOuter)(true);
		Tick(0.1F, 1);
		const auto* mid = firstConcat(commandsOf(*s));
		ASSERT_NE(mid, nullptr);
		EXPECT_GT(mid->Matrix.M[2], 0.0F);
		EXPECT_LT(mid->Matrix.M[2], 50.0F);

		Tick(0.2F, 1);
		const auto* end = firstConcat(commandsOf(*s));
		ASSERT_NE(end, nullptr);
		EXPECT_FLOAT_EQ(end->Matrix.M[2], 50.0F);

		mocca::Application::main->SetReducedMotion(false);
	}

	struct ReducedHookProbe
	{
		float Value = -1.0F;
		int Completes = 0;
		std::optional<mocca::StateSetter<float>> SetTarget;
	};
	ReducedHookProbe reducedHookProbe;

	auto reducedHookComponent() -> mocca::Element
	{
		auto [target, setTarget] = mocca::useState(0.0F);
		if (!reducedHookProbe.SetTarget)
		{
			reducedHookProbe.SetTarget.emplace(setTarget);
		}
		mocca::AnimationOptions opts;
		opts.Curve = mocca::anim::presets::cubic::Linear;
		opts.Duration = 0.2F;
		opts.OnComplete = []() -> void { reducedHookProbe.Completes++; };
		auto [value, control] = mocca::useAnimation(target, opts);
		(void)control;
		reducedHookProbe.Value = value;
		return box(50, 50);
	}

	TEST_F(AnimationTest, ReducedMotionHooksCompleteImmediately)
	{
		reducedHookProbe = {};
		mocca::Application::main->SetReducedMotion(true);
		auto* s = AddSurface(
			{.Width = 50, .Height = 50, .Title = "reduced-hook"},
			[]() -> mocca::Element { return reducedHookComponent(); }
		);
		(void)s;

		Tick();
		(*reducedHookProbe.SetTarget)(1.0F);
		Tick(0.016F, 1);
		EXPECT_FLOAT_EQ(reducedHookProbe.Value, 1.0F);
		Tick(0.016F, 1);
		EXPECT_EQ(reducedHookProbe.Completes, 1);

		mocca::Application::main->SetReducedMotion(false);
	}

	TEST_F(AnimationTest, TimeScaleScalesStyleAndHookAnimations)
	{
		std::optional<mocca::StateSetter<bool>> setOnOuter;
		auto* s = AddSurface(
			{.Width = 200, .Height = 100, .Title = "time-scale"},
			[&]() -> mocca::Element
			{
				using namespace mocca::styles;
				auto [on, setOn] = mocca::useState(false);
				if (!setOnOuter)
				{
					setOnOuter.emplace(setOn);
				}

				return mocca::box({
					.Style = {
						Width(px(40)),
						Height(px(40)),
						Translate({
							.X = px(on ? 50.0F : 0.0F),
							.Y = px(0),
						}),
						Transition(
							StyleProperty::Translate,
							0.2F,
							mocca::anim::presets::cubic::Linear
						),
					},
				});
			}
		);

		Tick();
		mocca::Application::main->SetTimeScale(0.5F);
		EXPECT_FLOAT_EQ(mocca::Application::main->TimeScale(), 0.5F);

		(*setOnOuter)(true);
		Tick(0.1F, 1);
		{
			const auto* mid = firstConcat(commandsOf(*s));
			ASSERT_NE(mid, nullptr);
			EXPECT_NEAR(mid->Matrix.M[2], 12.5F, 1.0F);
		}

		Tick(0.1F, 1);
		{
			const auto* mid = firstConcat(commandsOf(*s));
			ASSERT_NE(mid, nullptr);
			EXPECT_NEAR(mid->Matrix.M[2], 25.0F, 1.0F);
		}

		mocca::Application::main->SetTimeScale(0.0F);
		Tick(0.2F, 1);
		{
			const auto* frozen = firstConcat(commandsOf(*s));
			ASSERT_NE(frozen, nullptr);
			EXPECT_NEAR(frozen->Matrix.M[2], 25.0F, 1.0F);
		}

		mocca::Application::main->SetTimeScale(-2.0F);
		EXPECT_FLOAT_EQ(mocca::Application::main->TimeScale(), 0.0F);
		mocca::Application::main->SetTimeScale(1.0F);
		Tick(0.2F, 1);
		{
			const auto* end = firstConcat(commandsOf(*s));
			ASSERT_NE(end, nullptr);
			EXPECT_FLOAT_EQ(end->Matrix.M[2], 50.0F);
		}

		reducedHookProbe = {};
		auto* hookSurface = AddSurface(
			{.Width = 50, .Height = 50, .Title = "time-scale-hook"},
			[]() -> mocca::Element { return reducedHookComponent(); }
		);
		(void)hookSurface;
		Tick();
		mocca::Application::main->SetTimeScale(0.5F);
		(*reducedHookProbe.SetTarget)(1.0F);
		Tick(0.0F, 1);
		Tick(0.1F, 1);
		EXPECT_NEAR(reducedHookProbe.Value, 0.25F, 0.02F);
		mocca::Application::main->SetTimeScale(1.0F);
	}

	namespace
	{
		std::optional<mocca::StateSetter<bool>> fontSizeToggler;
	}

	TEST_F(AnimationTest, FontSizeTransition)
	{
		using namespace mocca::styles;
		fontSizeToggler.reset();

		auto* s = AddSurface(
			{.Width = 200, .Height = 100, .Title = "font-transition"},
			[]() -> mocca::Element
			{
				auto [on, setOn] = mocca::useState(false);
				if (!fontSizeToggler)
				{
					fontSizeToggler.emplace(setOn);
				}

				return mocca::box({
					.Style = {
						FontSize(px(on ? 40.0F : 20.0F)),
						Width(em(2.0F)),
						Height(px(20.0F)),
						Transition(
							StyleProperty::FontSize,
							ms(100.0F),
							mocca::anim::presets::cubic::Linear
						),
					},
				});
			}
		);

		Tick();
		ASSERT_NE(s->Tree(), nullptr);
		EXPECT_FLOAT_EQ(YGNodeLayoutGetWidth(s->Tree()->YogaNode), 40.0F);

		(*fontSizeToggler)(true);
		Tick(0.05, 1);
		EXPECT_NEAR(YGNodeLayoutGetWidth(s->Tree()->YogaNode), 60.0F, 1.0F);

		Tick(0.05, 4);
		EXPECT_FLOAT_EQ(YGNodeLayoutGetWidth(s->Tree()->YogaNode), 80.0F);
	}

	TEST_F(AnimationTest, ViewportResizeRetargetsWidthTransition)
	{
		using namespace mocca::styles;

		auto* s = AddSurface(
			{.Width = 400, .Height = 100, .Title = "viewport-transition"},
			[]() -> mocca::Element
			{
				return mocca::box({
					.Style = {
						Width(vw(50.0F)),
						Height(px(20.0F)),
						Transition(
							StyleProperty::Width,
							ms(100.0F),
							mocca::anim::presets::cubic::Linear
						),
					},
				});
			}
		);

		Tick();
		ASSERT_NE(s->Tree(), nullptr);
		EXPECT_FLOAT_EQ(YGNodeLayoutGetWidth(s->Tree()->YogaNode), 200.0F);

		s->SetFrame({.X = 0, .Y = 0, .Width = 800, .Height = 100});
		Tick(0.05, 1);
		EXPECT_NEAR(YGNodeLayoutGetWidth(s->Tree()->YogaNode), 300.0F, 1.0F);

		Tick(0.05, 4);
		EXPECT_FLOAT_EQ(YGNodeLayoutGetWidth(s->Tree()->YogaNode), 400.0F);
	}
}
