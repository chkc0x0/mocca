#include "TestSupport.h"
#include "core/Hooks.h"
#include "core/Node.h"
#include "core/NodeRef.h"
#include "core/Hooks.h"
#include "style/StyleEnums.h"
#include "widgets/Button.h"
#include <optional>
#include <string>

namespace mtest
{
	using namespace mocca::styles;

	using ComponentTest = SurfaceTest;

	struct CardProps
	{
		mocca::ElementKey Key = mc_keyNone;
		mocca::NodeRef* Ref = nullptr;
		mocca::styles::StyleList Style;
		mocca::aria::A11y A11y = nullptr;
		std::string Label = "card";
	};

	struct BadgeProps
	{
		mocca::ElementKey Key = mc_keyNone;
		mocca::NodeRef* Ref = nullptr;
		mocca::styles::StyleList Style;
		mocca::aria::A11y A11y = nullptr;
		int Count = 0;
	};

	auto card(const CardProps& props) -> mocca::Element
	{
		return mocca::box(
			mocca::BoxDescriptor{
				.Style =
					{
						Width(px(40.0F)),
						Height(px(40.0F)),
						BackgroundColor(mocca::colors::Red),
					},
				.Children = {mocca::text(props.Label)},
				.Id = "rendered",
			}
		);
	}

	auto badge(const BadgeProps& props) -> mocca::Element
	{
		return mocca::box(
			mocca::BoxDescriptor{
				.Style =
					{
						Width(px(10.0F)),
						Height(px(10.0F)),
					},
				.Children = {mocca::text(std::to_string(props.Count))},
				.Id = "badge",
			}
		);
	}

	auto fragmentCard(const CardProps& props) -> mocca::Element
	{
		return mocca::fragment({
			mocca::box(
				mocca::BoxDescriptor{
					.Style = {Height(px(5.0F))},
					.Id = "first",
				}
			),
			mocca::box(
				mocca::BoxDescriptor{
					.Style = {Height(px(5.0F))},
					.Id = "second",
				}
			),
		});
	}

	TEST_F(ComponentTest, StyleRefLandOnRenderedBox)
	{
		mocca::NodeRef ref;

		auto* s = AddSurface(
			{
				.Width = 200,
				.Height = 200,
				.Title = "forward",
			},
			[&ref]() -> mocca::Element
			{
				return mocca::box({
					.Children = {
						mocca::component(
							card,
							CardProps{
								.Ref = &ref,
								.Style = {
									Width(px(120.0F)),
									Margin(px(4.0F)),
								},
							}
						),
					},
				});
			}
		);

		ASSERT_NE(s, nullptr);
		Tick();

		ASSERT_TRUE(ref.Valid());
		EXPECT_EQ(ref.ElementId(), "rendered");
		EXPECT_FLOAT_EQ(ref.Rect().Width, 120.0F);
		EXPECT_FLOAT_EQ(ref.Rect().Height, 40.0F);

		auto* box = mocca::detail::Node::FindById(s->Tree(), "rendered");
		ASSERT_NE(box, nullptr);
		EXPECT_NE(box->Parent, nullptr);
		EXPECT_TRUE(box->Parent->IsComponent());
	}

	TEST_F(ComponentTest, FragmentRootForwardsToFirstChild)
	{
		mocca::NodeRef ref;

		auto* s = AddSurface(
			{
				.Width = 200,
				.Height = 200,
				.Title = "fragment-forward",
			},
			[&ref]() -> mocca::Element
			{
				return mocca::component(
					fragmentCard,
					CardProps{
						.Ref = &ref,
						.Style = {Width(px(30.0F))},
					}
				);
			}
		);

		ASSERT_NE(s, nullptr);
		Tick();

		ASSERT_TRUE(ref.Valid());
		EXPECT_EQ(ref.ElementId(), "first");
		EXPECT_FLOAT_EQ(ref.Rect().Width, 30.0F);

		EXPECT_FALSE(s->GetElementById("second").HasClass("anything"));
	}

	TEST_F(ComponentTest, PropRefKeepsWidgetWorking)
	{
		mocca::NodeRef ref;
		int presses = 0;

		auto* s = AddSurface(
			{
				.Width = 200,
				.Height = 200,
				.Title = "widget-props-ref",
			},
			[&]() -> mocca::Element
			{
				return mocca::widgets::Button({
					.Ref = &ref,
					.Style = {Width(px(90.0F))},
					.OnPress = [&presses](mocca::PointerEvent&) -> void
					{ presses++; },
					.Children = {mocca::text("pressed")},
				});
			}
		);

		ASSERT_NE(s, nullptr);
		Tick();

		ASSERT_TRUE(ref.Valid());
		EXPECT_FLOAT_EQ(ref.Rect().Width, 90.0F);
		EXPECT_GT(ref.Rect().Height, 0.0F);

		auto rect = ref.Rect();
		InputSequence{}
			.Down(rect.X + 5.0F, rect.Y + 5.0F)
			.Up(rect.X + 5.0F, rect.Y + 5.0F)
			.Flush(*s);

		EXPECT_EQ(presses, 1);
	}

	TEST_F(ComponentTest, ChangingComponentTypeRemounts)
	{
		enum class Which
		{
			Card,
			Badge,
		};

		static std::optional<mocca::StateSetter<Which>> setWhich;
		setWhich.reset();

		auto* s = AddSurface(
			{
				.Width = 200,
				.Height = 200,
				.Title = "type-change",
			},
			[]() -> mocca::Element
			{
				auto [which, set] = mocca::useState(Which::Card);
				setWhich.emplace(set);

				return mocca::box(
					mocca::BoxDescriptor{
						.Children = {
							which == Which::Badge
								? mocca::component(
									  badge,
									  BadgeProps{.Count = 3}
								  )
								: mocca::component(
									  card,
									  CardProps{.Label = "before"}
								  ),
						},
					}
				);
			}
		);

		ASSERT_NE(s, nullptr);
		Tick();

		auto card = s->GetElementById("rendered");
		ASSERT_TRUE(card.Valid());
		auto cardId = card.Id();

		ASSERT_TRUE(setWhich.has_value());
		(*setWhich)(Which::Badge);
		Tick();

		EXPECT_FALSE(s->GetElementById("rendered").Valid());
		auto badgeNode = s->GetElementById("badge");
		ASSERT_TRUE(badgeNode.Valid());
		EXPECT_NE(badgeNode.Id(), cardId);
		EXPECT_FALSE(Saw("props do not match"));

		(*setWhich)(Which::Card);
		Tick();
		EXPECT_TRUE(s->GetElementById("rendered").Valid());
		EXPECT_FALSE(s->GetElementById("badge").Valid());
		EXPECT_FALSE(Saw("props do not match"));
	}

	TEST_F(ComponentTest, MismatchedPropsRenderNothing)
	{
		auto* s = AddSurface(
			{
				.Width = 100,
				.Height = 100,
				.Title = "bad-cast",
			},
			[]() -> mocca::Element
			{ return mocca::component(card, CardProps{}); }
		);

		ASSERT_NE(s, nullptr);
		Tick();

		auto element = mocca::component(card, CardProps{});
		const auto& component = std::get<mocca::ComponentElement>(element.Node);

		EXPECT_THROW(component.Fn(std::any{1}), std::bad_any_cast);

		auto rendered = mocca::Element::Render(component.Fn, std::any{1}, 1U);
		EXPECT_TRUE(rendered.IsBox());
		EXPECT_TRUE(Saw("props do not match"));
	}

	struct SwappedRootProps
	{
		mc_baseComponentProps;
		bool Flip = false;
	};

	auto swappedRoot(const SwappedRootProps& props) -> mocca::Element
	{
		return mocca::box(
			mocca::BoxDescriptor{
				.Key = props.Flip ? 2 : 1,
				.Style =
					{
						Width(px(props.Flip ? 70.0F : 30.0F)),
						Height(px(30.0F)),
					},
				.Id = props.Flip ? "flipped" : "plain",
			}
		);
	}

	TEST_F(ComponentTest, SwappingProducedRootStillLaysOut)
	{
		static std::optional<mocca::StateSetter<bool>> setFlip;
		setFlip.reset();

		auto* s = AddSurface(
			{.Width = 200, .Height = 200, .Title = "swapped-root"},
			[]() -> mocca::Element
			{
				auto [flip, set] = mocca::useState(false);
				setFlip.emplace(set);

				return mocca::box(
					mocca::BoxDescriptor{
						.Children = {
							mocca::component(
								swappedRoot,
								SwappedRootProps{.Flip = flip}
							),
						},
					}
				);
			}
		);

		ASSERT_NE(s, nullptr);
		Tick();

		auto plain = s->GetElementById("plain");
		ASSERT_TRUE(plain.Valid());
		EXPECT_FLOAT_EQ(plain.Rect().Width, 30.0F);

		ASSERT_TRUE(setFlip.has_value());
		(*setFlip)(true);
		Tick();

		auto flipped = s->GetElementById("flipped");
		ASSERT_TRUE(flipped.Valid());
		EXPECT_FLOAT_EQ(flipped.Rect().Width, 70.0F);
	}

	TEST_F(ComponentTest, StyleFlowsNestedComponents)
	{
		auto* s = AddSurface(
			{.Width = 200, .Height = 200, .Title = "nested-flow"},
			[]() -> mocca::Element
			{
				return mocca::component(
					[](const CardProps& props) -> mocca::Element
					{
						return mocca::component(
							card,
							CardProps{.Label = "nested"}
						);
					},
					CardProps{
						.Style = {Width(px(50.0F))},
					}
				);
			}
		);

		ASSERT_NE(s, nullptr);
		Tick();

		auto box = s->GetElementById("rendered");
		ASSERT_TRUE(box.Valid());
		EXPECT_FLOAT_EQ(box.Rect().Width, 50.0F);
	}

	TEST_F(ComponentTest, RefSheetFlow)
	{
		mocca::NodeRef ref;

		struct WrapProps
		{
			mocca::ElementKey Key = mc_keyNone;
			mocca::NodeRef* Ref = nullptr;
			StyleList Style;
			mocca::aria::A11y A11y = nullptr;
			mocca::styles::SheetScope Sheet;
		};

		auto* s = AddSurface(
			{.Width = 200, .Height = 200, .Title = "nested-ref-sheet"},
			[&ref]() -> mocca::Element
			{
				auto sheet = mocca::useStyleSheet({
					{.Selector = "StyledBox",
					 .Declarations = {BackgroundColor(mocca::colors::Red)}},
				});

				auto outer = mocca::component(
					[]() -> mocca::Element
					{
						return mocca::box(
							mocca::BoxDescriptor{
								.Style =
									{
										Width(px(40.0F)),
										Height(px(40.0F)),
									},
								.Id = "rendered",
							}
						);
					},
					mocca::ElementKey{},
					"StyledBox"
				);

				return mocca::component(
					[outer](const WrapProps&) -> mocca::Element
					{ return outer; },
					WrapProps{
						.Ref = &ref,
						.Style = {Width(px(50.0F))},
						.Sheet = sheet,
					},
					{},
					"wrapper"
				);
			}
		);

		ASSERT_NE(s, nullptr);
		Tick(2);

		ASSERT_TRUE(ref.Valid());
		EXPECT_EQ(ref.ElementId(), "rendered");
		EXPECT_FLOAT_EQ(ref.Rect().Width, 50.0F);
		EXPECT_TRUE(rectHasColor(commandsOf(*s), mocca::colors::Red));
	}
}
