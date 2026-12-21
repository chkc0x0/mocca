#include "TestSupport.h"
#include "anim/Animate.h"
#include "anim/Presets.h"
#include "anim/Value.h"
#include "anim/MotionHooks.h"
#include "core/Context.h"
#include "core/Hooks.h"
#include "core/Node.h"
#include "core/Surface.h"
#include "core/NodeRef.h"
#include "style/StyleBuilder.h"
#include <optional>

namespace mtest
{
	using mocca::BoxDescriptor;
	using mocca::Element;
	using mocca::ElementKey;
	using mocca::NodeRef;
	using namespace mocca::styles;

	class ValueTest : public SurfaceTest
	{
	public:
		explicit ValueTest(const char* id = "mocca.test.value")
			: SurfaceTest(id)
		{
		}
	};

	struct ValueProbe
	{
		mocca::anim::MotionValue<float> Value;
		int Renders = 0;
		int Changes = 0;
		float ChangedTo = -1.0F;
	};
	ValueProbe valueProbe;

	auto subscriberValueComponent() -> Element
	{
		valueProbe.Value = mocca::useMotionValue(1.0F);
		valueProbe.Renders++;
		return box(30, 30);
	}

	auto renderReadValueComponent() -> Element
	{
		valueProbe.Value = mocca::useMotionValue(1.0F);
		valueProbe.Renders++;
		valueProbe.ChangedTo = valueProbe.Value.Get();
		return box(30, 30);
	}

	TEST_F(ValueTest, MotionValueSubscriberWithoutRender)
	{
		valueProbe = {};
		auto* s = AddSurface(
			{.Width = 60, .Height = 60, .Title = "value-sub"},
			[]() -> Element { return subscriberValueComponent(); }
		);
		(void)s;

		Tick();
		int renders = valueProbe.Renders;
		ASSERT_TRUE(valueProbe.Value.Valid());

		auto sub = valueProbe.Value.OnChange(
			[&](float v) -> void
			{
				valueProbe.Changes++;
				valueProbe.ChangedTo = v;
			}
		);

		valueProbe.Value.Set(5.0F);
		EXPECT_EQ(valueProbe.Changes, 1);
		EXPECT_FLOAT_EQ(valueProbe.ChangedTo, 5.0F);
		EXPECT_FLOAT_EQ(valueProbe.Value.Get(), 5.0F);

		Tick(0.016F, 2);
		EXPECT_EQ(valueProbe.Renders, renders);

		sub.Cancel();
		valueProbe.Value.Set(6.0F);
		EXPECT_EQ(valueProbe.Changes, 1);
	}

	TEST_F(ValueTest, MotionValueRenderReadReRenders)
	{
		valueProbe = {};
		auto* s = AddSurface(
			{.Width = 60, .Height = 60, .Title = "value-render"},
			[]() -> Element { return renderReadValueComponent(); }
		);
		(void)s;

		Tick();
		EXPECT_FLOAT_EQ(valueProbe.ChangedTo, 1.0F);
		int renders = valueProbe.Renders;

		valueProbe.Value.Set(3.0F);
		Tick();
		EXPECT_GT(valueProbe.Renders, renders);
		EXPECT_FLOAT_EQ(valueProbe.ChangedTo, 3.0F);
	}

	struct TransformProbe
	{
		mocca::anim::MotionValue<float> Source;
		mocca::anim::MotionValue<float> Doubled;
		mocca::anim::MotionValue<float> Plus;
		float Rendered = -1.0F;
	};
	TransformProbe transformProbe;

	auto transformComponent() -> Element
	{
		auto source = mocca::useMotionValue(2.0F);
		auto doubled = mocca::useTransform(
			source,
			[](float v) -> float { return v * 2.0F; }
		);
		auto plus = mocca::useTransform(
			doubled,
			[](float v) -> float { return v + 1.0F; }
		);
		transformProbe.Source = std::move(source);
		transformProbe.Doubled = std::move(doubled);
		transformProbe.Plus = plus;
		transformProbe.Rendered = plus.Get();
		return box(30, 30);
	}

	TEST_F(ValueTest, TransformChain)
	{
		transformProbe = {};
		auto* s = AddSurface(
			{.Width = 60, .Height = 60, .Title = "transform"},
			[]() -> Element { return transformComponent(); }
		);
		(void)s;

		Tick();
		EXPECT_FLOAT_EQ(transformProbe.Rendered, 5.0F);
		EXPECT_FLOAT_EQ(transformProbe.Plus.Get(), 5.0F);

		transformProbe.Source.Set(5.0F);
		EXPECT_FLOAT_EQ(transformProbe.Doubled.Get(), 10.0F);
		EXPECT_FLOAT_EQ(transformProbe.Plus.Get(), 11.0F);

		Tick();
		EXPECT_FLOAT_EQ(transformProbe.Rendered, 11.0F);
	}

	struct SpringProbe
	{
		mocca::anim::MotionValue<float> Source;
		mocca::anim::MotionValue<float> Sprung;
		float Rendered = -1.0F;
	};
	SpringProbe springProbe;

	auto springComponent() -> Element
	{
		auto source = mocca::useMotionValue(0.0F);
		auto sprung = mocca::useSpring(
			source,
			mocca::anim::spring(300.0F, 20.0F, 1.0F),
			0.2F
		);
		springProbe.Source = std::move(source);
		springProbe.Sprung = sprung;
		springProbe.Rendered = sprung.Get();
		return box(30, 30);
	}

	TEST_F(ValueTest, SpringFollowsSource)
	{
		springProbe = {};
		auto* s = AddSurface(
			{.Width = 60, .Height = 60, .Title = "spring-value"},
			[]() -> Element { return springComponent(); }
		);
		(void)s;

		Tick();
		EXPECT_FLOAT_EQ(springProbe.Sprung.Get(), 0.0F);

		springProbe.Source.Set(10.0F);
		Tick(0.016F, 6);
		EXPECT_GT(springProbe.Sprung.Get(), 0.0F);
		EXPECT_LT(springProbe.Sprung.Get(), 10.0F);

		Tick(0.016F, 160);
		EXPECT_NEAR(springProbe.Sprung.Get(), 10.0F, 0.5F);
		EXPECT_NEAR(springProbe.Rendered, 10.0F, 1.0F);
	}

	struct ScrollProbe
	{
		NodeRef Viewport;
		NodeRef Inner;
		std::optional<mocca::anim::MotionValue<float>> ProgressY;
		std::optional<mocca::anim::MotionValue<float>> OffsetY;
		float Rendered = -1.0F;
	};
	ScrollProbe scrollProbe;

	auto scrollHookComponent() -> Element
	{
		auto scroll = mocca::useScroll(&scrollProbe.Inner);
		scrollProbe.ProgressY = scroll.ProgressY;
		scrollProbe.OffsetY = scroll.Y;
		scrollProbe.Rendered = scroll.ProgressY.Get();
		return mocca::box({
			.Style =
				{
					Width(px(100)),
					Height(px(100)),
					Overflow(OverflowType::Scroll),
				},
			.Children =
				{
					mocca::box({
						.Key = ElementKey("scroll-content"),
						.Style =
							{
								Width(px(100)),
								Height(px(300)),
							},
						.Children =
							{
								mocca::box({
									.Key = ElementKey("scroll-inner"),
									.Style =
										{
											Width(px(20)),
											Height(px(20)),
											BackgroundColor(mocca::colors::Red),
										},
									.Ref = &scrollProbe.Inner,
								}),
							},
					}),
				},
			.Ref = &scrollProbe.Viewport,
		});
	}

	TEST_F(ValueTest, ScrollProgressFollowsOffset)
	{
		scrollProbe = {};
		auto* s = AddSurface(
			{.Width = 100, .Height = 100, .Title = "scroll-value"},
			[]() -> Element { return scrollHookComponent(); }
		);
		(void)s;

		Tick();
		Tick();
		ASSERT_TRUE(scrollProbe.Viewport.Valid());
		ASSERT_TRUE(scrollProbe.Inner.Valid());
		ASSERT_TRUE(scrollProbe.ProgressY.has_value());
		EXPECT_FLOAT_EQ(scrollProbe.ProgressY->Get(), 0.0F);

		EXPECT_GT(scrollProbe.Viewport.ScrollExtent().Y, 0.0F)
			<< "extent=" << scrollProbe.Viewport.ScrollExtent().Y;
		scrollProbe.Viewport.ScrollTo({.X = 0.0F, .Y = 100.0F});
		EXPECT_NEAR(scrollProbe.Viewport.ScrollOffset().Y, 100.0F, 1.0F);
		Tick(0.016F, 2);
		EXPECT_NEAR(scrollProbe.Viewport.ScrollOffset().Y, 100.0F, 1.0F);

		EXPECT_NEAR(scrollProbe.OffsetY->Get(), 100.0F, 1.0F);
		EXPECT_NEAR(scrollProbe.ProgressY->Get(), 0.5F, 0.02F);
		EXPECT_NEAR(scrollProbe.Rendered, 0.5F, 0.05F);
	}

	struct InViewProbe
	{
		NodeRef Inside;
		NodeRef Outside;
		mocca::anim::MotionValue<bool> InsideView;
		mocca::anim::MotionValue<bool> OutsideView;
		std::optional<mocca::StateSetter<bool>> SetVisible;
		int Enters = 0;
		int Leaves = 0;
	};
	InViewProbe inViewProbe;

	auto inViewComponent() -> Element
	{
		auto [visible, setVisible] = mocca::useState(false);
		if (!inViewProbe.SetVisible)
		{
			inViewProbe.SetVisible.emplace(setVisible);
		}

		auto insideView = mocca::useInView(
			&inViewProbe.Inside,
			mocca::InViewOptions{
				.OnEnter = []() -> void { inViewProbe.Enters++; },
				.OnLeave = []() -> void { inViewProbe.Leaves++; },
			}
		);
		auto outsideView = mocca::useInView(&inViewProbe.Outside);
		inViewProbe.InsideView = insideView.InView;
		inViewProbe.OutsideView = outsideView.InView;

		return mocca::box({
			.Style =
				{
					Width(px(100)),
					Height(px(100)),
				},
			.Children = {
				mocca::box({
					.Key = ElementKey("iv-inside"),
					.Style =
						{
							Display(DisplayType::Flex),
							Position(PositionType::Absolute),
							Left(px(0)),
							Top(px(visible ? 10.0F : 150.0F)),
							Width(px(20)),
							Height(px(20)),
							BackgroundColor(mocca::colors::Red),
						},
					.Ref = &inViewProbe.Inside,
				}),
				mocca::box({
					.Key = ElementKey("iv-outside"),
					.Style =
						{
							Display(DisplayType::Flex),
							Position(PositionType::Absolute),
							Left(px(0)),
							Top(px(300)),
							Width(px(20)),
							Height(px(20)),
							BackgroundColor(mocca::colors::Blue),
						},
					.Ref = &inViewProbe.Outside,
				}),
			},
		});
	}

	struct VelocityProbe
	{
		mocca::anim::MotionValue<float> Source;
		mocca::anim::MotionValue<float> Velocity;
		float Rendered = 0.0F;
	};
	VelocityProbe velocityProbe;

	auto velocityComponent() -> Element
	{
		auto source = mocca::useMotionValue(0.0F);
		auto velocity = mocca::useVelocity(source);
		velocityProbe.Source = std::move(source);
		velocityProbe.Velocity = velocity;
		velocityProbe.Rendered = velocity.Get();
		return box(30, 30);
	}

	TEST_F(ValueTest, VelocityFollowsSourceChanges)
	{
		velocityProbe = {};
		auto* s = AddSurface(
			{.Width = 60, .Height = 60, .Title = "velocity"},
			[]() -> Element { return velocityComponent(); }
		);
		(void)s;

		Tick();
		velocityProbe.Source.Set(10.0F);
		Tick(0.1F, 1);
		velocityProbe.Source.Set(20.0F);
		EXPECT_NEAR(velocityProbe.Velocity.Get(), 100.0F, 5.0F);
	}

	TEST_F(ValueTest, InViewTracksViewport)
	{
		inViewProbe = {};
		auto* s = AddSurface(
			{.Width = 100, .Height = 100, .Title = "inview"},
			[]() -> Element { return inViewComponent(); }
		);
		(void)s;

		Tick(0.016F, 3);
		EXPECT_FALSE(inViewProbe.InsideView.Get());
		EXPECT_FALSE(inViewProbe.OutsideView.Get());

		(*inViewProbe.SetVisible)(true);
		Tick(0.016F, 3);
		EXPECT_TRUE(inViewProbe.InsideView.Get());
		EXPECT_FALSE(inViewProbe.OutsideView.Get());
		EXPECT_EQ(inViewProbe.Enters, 1);
		EXPECT_EQ(inViewProbe.Leaves, 0);

		(*inViewProbe.SetVisible)(false);
		Tick(0.016F, 3);
		EXPECT_FALSE(inViewProbe.InsideView.Get());
		EXPECT_EQ(inViewProbe.Leaves, 1);
	}

	struct AnimateProbe
	{
		NodeRef Box;
		int Renders = 0;
	};
	AnimateProbe animateProbe;

	auto animateComponent() -> Element
	{
		animateProbe.Renders++;
		return mocca::box({
			.Key = ElementKey("animate-box"),
			.Style =
				{
					Width(px(40)),
					Height(px(40)),
					BackgroundColor(mocca::colors::Red),
				},
			.Ref = &animateProbe.Box,
		});
	}

	TEST_F(ValueTest, ImperativeAnimateWithoutRender)
	{
		animateProbe = {};
		auto* s = AddSurface(
			{.Width = 220, .Height = 100, .Title = "imperative-animate"},
			[]() -> Element { return animateComponent(); }
		);
		(void)s;

		Tick();
		ASSERT_TRUE(animateProbe.Box.Valid());
		int renders = animateProbe.Renders;
		EXPECT_NEAR(animateProbe.Box.LayoutRect().Width, 40.0F, 0.5F);

		bool thenCalled = false;
		auto handle = mocca::anim::animate(
			&animateProbe.Box,
			{Width(px(140))},
			{
				.Curve = mocca::anim::presets::cubic::Linear,
				.Duration = 0.2F,
			}
		);
		handle.Then([&]() -> void { thenCalled = true; });

		Tick(0.1F, 1);
		EXPECT_NEAR(animateProbe.Box.LayoutRect().Width, 90.0F, 1.0F);
		EXPECT_EQ(animateProbe.Renders, renders);
		EXPECT_FALSE(handle.Finished());

		Tick(0.15F, 1);
		EXPECT_NEAR(animateProbe.Box.LayoutRect().Width, 140.0F, 0.5F);
		EXPECT_EQ(animateProbe.Renders, renders);
		EXPECT_TRUE(handle.Finished());
		EXPECT_TRUE(thenCalled);
	}

	TEST_F(ValueTest, ImperativeAnimateStopKeepsValue)
	{
		animateProbe = {};
		auto* s = AddSurface(
			{.Width = 220, .Height = 100, .Title = "imperative-stop"},
			[]() -> Element { return animateComponent(); }
		);
		(void)s;

		Tick();
		int renders = animateProbe.Renders;

		bool thenCalled = false;
		auto handle = mocca::anim::animate(
			&animateProbe.Box,
			{Width(px(140))},
			{
				.Curve = mocca::anim::presets::cubic::Linear,
				.Duration = 0.2F,
			}
		);
		handle.Then([&]() -> void { thenCalled = true; });

		Tick(0.1F, 1);
		float mid = animateProbe.Box.LayoutRect().Width;
		EXPECT_NEAR(mid, 90.0F, 1.0F);

		handle.Stop();
		EXPECT_TRUE(handle.Finished());
		Tick(0.2F, 1);
		EXPECT_NEAR(animateProbe.Box.LayoutRect().Width, mid, 1.0F);
		EXPECT_EQ(animateProbe.Renders, renders);
		EXPECT_FALSE(thenCalled);
	}

	TEST_F(ValueTest, ImperativeAnimateDelayMirror)
	{
		animateProbe = {};
		auto* s = AddSurface(
			{.Width = 220, .Height = 100, .Title = "imperative-repeat"},
			[]() -> Element { return animateComponent(); }
		);
		(void)s;

		Tick();
		int renders = animateProbe.Renders;

		int completions = 0;
		auto handle = mocca::anim::animate(
			&animateProbe.Box,
			{Width(px(80))},
			{
				.Curve = mocca::anim::presets::cubic::Linear,
				.Duration = 0.1F,
				.Delay = 0.1F,
				.Repeat = 1,
				.RepeatType = mocca::anim::RepeatType::Mirror,
				.OnComplete = [&]() -> void { completions++; },
			}
		);

		Tick(0.05F, 1);
		EXPECT_NEAR(animateProbe.Box.LayoutRect().Width, 40.0F, 0.5F);

		Tick(0.06F, 1);
		EXPECT_NEAR(animateProbe.Box.LayoutRect().Width, 44.0F, 1.0F);

		Tick(0.09F, 1);
		EXPECT_NEAR(animateProbe.Box.LayoutRect().Width, 80.0F, 1.0F);
		EXPECT_EQ(completions, 0);

		Tick(0.05F, 1);
		EXPECT_NEAR(animateProbe.Box.LayoutRect().Width, 60.0F, 1.5F);

		Tick(0.06F, 1);
		EXPECT_NEAR(animateProbe.Box.LayoutRect().Width, 40.0F, 1.0F);
		EXPECT_TRUE(handle.Finished());
		EXPECT_EQ(completions, 1);
		EXPECT_EQ(animateProbe.Renders, renders);
	}

	auto addValueSheet(
		mocca::Surface* surface,
		std::string_view selector,
		mocca::styles::StyleList declarations
	) -> bool
	{
		mocca::styles::StyleSheet sheet;
		if (!sheet.Add(selector, std::move(declarations)))
		{
			return false;
		}
		surface->StyleSheets().Add(std::move(sheet));
		return true;
	}

	TEST_F(ValueTest, InViewStateDrivesStyle)
	{
		NodeRef scroll;
		NodeRef target;
		auto* s = AddSurface(
			{.Width = 100, .Height = 100, .Title = "inview-state"},
			[&scroll, &target]() -> Element
			{
				return mocca::box({
					.Style =
						{
							Width(px(100)),
							Height(px(100)),
							FlexDirection(FlexDirections::Column),
							Overflow(OverflowType::Scroll),
						},
					.Children =
						{
							mocca::box({
								.Style =
									{
										Width(px(100)),
										Height(px(230)),
										FlexShrink(0.0F),
									},
							}),
							mocca::box({
								.Key = ElementKey("iv-state-target"),
								.Style =
									{
										Width(px(100)),
										Height(px(20)),
										FlexShrink(0.0F),
									},
								.Ref = &target,
								.Class = "iv-target",
								.InView = mocca::inView({.Threshold = 1.0F}),
							}),
						},
					.Ref = &scroll,
				});
			}
		);
		ASSERT_TRUE(addValueSheet(
			s,
			".iv-target",
			{
				BackgroundColor(mocca::colors::Transparent),
				Transition(
					StyleProperty::BackgroundColor,
					0.1F,
					mocca::anim::presets::cubic::Linear
				),
			}
		));
		ASSERT_TRUE(addValueSheet(
			s,
			".iv-target:inview",
			{BackgroundColor(mocca::colors::Red)}
		));

		Tick(0.016F, 2);
		EXPECT_FALSE(target.HasState("inview"));
		EXPECT_EQ(firstFillColor(commandsOf(*s)), mocca::colors::Transparent);

		scroll.ScrollTo({.X = 0.0F, .Y = 150.0F});
		Tick(0.016F, 1);
		EXPECT_TRUE(target.HasState("inview"));
		Tick(0.11F, 1);
		EXPECT_EQ(firstFillColor(commandsOf(*s)), mocca::colors::Red);

		scroll.ScrollTo({.X = 0.0F, .Y = 0.0F});
		Tick(0.016F, 1);
		EXPECT_FALSE(target.HasState("inview"));
		Tick(0.2F, 1);
		EXPECT_EQ(firstFillColor(commandsOf(*s)), mocca::colors::Transparent);
	}

	struct InViewMarginProbe
	{
		NodeRef MarginNode;
		NodeRef OnceNode;
		std::optional<mocca::StateSetter<bool>> SetFar;
	};
	InViewMarginProbe inViewMarginProbe;

	auto inViewMarginComponent() -> Element
	{
		auto [far, setFar] = mocca::useState(false);
		if (!inViewMarginProbe.SetFar)
		{
			inViewMarginProbe.SetFar.emplace(setFar);
		}

		float top = far ? 300.0F : 110.0F;
		auto style = [top](float left) -> StyleList
		{
			return {
				Position(PositionType::Absolute),
				Left(px(left)),
				Top(px(top)),
				Width(px(20)),
				Height(px(20)),
				BackgroundColor(mocca::colors::Red),
			};
		};

		return mocca::box({
			.Style =
				{
					Width(px(100)),
					Height(px(100)),
				},
			.Children = {
				mocca::box({
					.Key = ElementKey("iv-margin"),
					.Style = style(0.0F),
					.Ref = &inViewMarginProbe.MarginNode,
					.InView = mocca::inView({
						.RootMargin =
							{
								.Top = 0.0F,
								.Right = 0.0F,
								.Bottom = 30.0F,
								.Left = 0.0F,
							},
					}),
				}),
				mocca::box({
					.Key = ElementKey("iv-once"),
					.Style = style(30.0F),
					.Ref = &inViewMarginProbe.OnceNode,
					.InView = mocca::inView({
						.Once = true,
						.RootMargin = {
							.Top = 0.0F,
							.Right = 0.0F,
							.Bottom = 30.0F,
							.Left = 0.0F,
						},
					}),
				}),
			},
		});
	}

	TEST_F(ValueTest, InViewRootMarginAndOnce)
	{
		inViewMarginProbe = {};
		auto* s = AddSurface(
			{.Width = 100, .Height = 100, .Title = "inview-margin"},
			[]() -> Element { return inViewMarginComponent(); }
		);
		(void)s;

		Tick(0.016F, 2);
		EXPECT_TRUE(inViewMarginProbe.MarginNode.HasState("inview"));
		EXPECT_TRUE(inViewMarginProbe.OnceNode.HasState("inview"));

		(*inViewMarginProbe.SetFar)(true);
		Tick(0.016F, 2);
		EXPECT_FALSE(inViewMarginProbe.MarginNode.HasState("inview"));
		EXPECT_TRUE(inViewMarginProbe.OnceNode.HasState("inview"));
	}

	TEST_F(ValueTest, ReducedMotionAnimateSnaps)
	{
		animateProbe = {};
		auto* s = AddSurface(
			{.Width = 200, .Height = 100, .Title = "animate-reduced"},
			[]() -> Element { return animateComponent(); }
		);
		Tick();
		ASSERT_TRUE(animateProbe.Box.Valid());

		mocca::Application::main->SetReducedMotion(true);
		int completes = 0;
		auto handle = mocca::anim::animate(
			&animateProbe.Box,
			{
				mocca::styles::Translate(
					{.X = mocca::styles::px(50.0F),
					 .Y = mocca::styles::px(0.0F)}
				),
			},
			mocca::anim::AnimateOptions{
				.Curve = mocca::anim::presets::cubic::Linear,
				.Duration = 0.5F,
				.OnComplete = [&]() -> void { completes++; },
			}
		);
		EXPECT_TRUE(handle.Finished());
		EXPECT_EQ(completes, 1);
		Tick(0.016F, 1);
		const auto* concat = firstConcat(commandsOf(*s));
		ASSERT_NE(concat, nullptr);
		EXPECT_FLOAT_EQ(concat->Matrix.M[2], 50.0F);
		mocca::Application::main->SetReducedMotion(false);
	}
}
