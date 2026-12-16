#include "TestSupport.h"
#include "anim/Interpolate.h"
#include "core/Application.h"
#include "style/ComputedStyle.h"
#include "style/StyleHelpers.h"
#include "style/StyleSet.h"
#include "style/StyleStore.h"
#include <variant>

namespace mtest
{
	using mocca::Color;
	using namespace mocca::styles;

	auto pathStyleCascade(const StyleList& list) -> ComputedStyle
	{
		return ComputedStyle::Cascade(StyleSet(list), ComputedStyle{});
	}

	auto pathStyleColorOr(const EnumValue<Color>& value, const Color& fallback)
		-> Color
	{
		const auto* color = std::get_if<Color>(&value);
		return color != nullptr ? *color : fallback;
	}

	TEST(PathStyleTest, InitialValues)
	{
		ComputedStyle style;

		const auto& fill = style.Get<StyleProperty::FillColor>();
		ASSERT_TRUE(std::holds_alternative<std::uint8_t>(fill));
		EXPECT_EQ(std::get<std::uint8_t>(fill), CurrentColor);

		const auto& stroke = style.Get<StyleProperty::StrokeColor>();
		ASSERT_TRUE(std::holds_alternative<Color>(stroke));
		EXPECT_EQ(std::get<Color>(stroke), mocca::colors::Transparent);

		EXPECT_EQ(style.Get<StyleProperty::StrokeWidth>(), (Length{0}));
		EXPECT_EQ(style.Get<StyleProperty::StrokeCap>(), StrokeCapType::Butt);
		EXPECT_EQ(
			style.Get<StyleProperty::StrokeJoin>(),
			StrokeJoinType::Miter
		);
		EXPECT_EQ(style.Get<StyleProperty::FillRule>(), FillRuleType::NonZero);
	}

	TEST(PathStyleTest, InheritedProperties)
	{
		auto child = pathStyleCascade({
			FillColor(mocca::colors::Red),
			StrokeColor(mocca::colors::Blue),
			StrokeWidth(px(3)),
			StrokeCap(StrokeCapType::Round),
			StrokeJoin(StrokeJoinType::Bevel),
			FillRule(FillRuleType::EvenOdd),
		});

		EXPECT_EQ(
			pathStyleColorOr(
				child.Get<StyleProperty::FillColor>(),
				mocca::colors::Transparent
			),
			mocca::colors::Red
		);
		EXPECT_EQ(
			pathStyleColorOr(
				child.Get<StyleProperty::StrokeColor>(),
				mocca::colors::Transparent
			),
			mocca::colors::Blue
		);
		EXPECT_EQ(child.Get<StyleProperty::StrokeWidth>(), px(3));
		EXPECT_EQ(child.Get<StyleProperty::StrokeCap>(), StrokeCapType::Round);
		EXPECT_EQ(
			child.Get<StyleProperty::StrokeJoin>(),
			StrokeJoinType::Bevel
		);
		EXPECT_EQ(child.Get<StyleProperty::FillRule>(), FillRuleType::EvenOdd);

		auto grandchild = ComputedStyle::Cascade(StyleSet(StyleList{}), child);
		EXPECT_EQ(
			pathStyleColorOr(
				grandchild.Get<StyleProperty::FillColor>(),
				mocca::colors::Transparent
			),
			mocca::colors::Red
		);
		EXPECT_EQ(grandchild.Get<StyleProperty::StrokeWidth>(), px(3));
	}

	TEST(PathStyleTest, ChildOverridesInheritedPaint)
	{
		ComputedStyle parent;
		parent.Inherited.FillColor = EnumValue<Color>{mocca::colors::Red};

		auto child = ComputedStyle::Cascade(
			StyleSet(StyleList{FillColor(mocca::colors::Green)}),
			parent
		);

		EXPECT_EQ(
			pathStyleColorOr(
				child.Get<StyleProperty::FillColor>(),
				mocca::colors::Transparent
			),
			mocca::colors::Green
		);
	}

	TEST(PathStyleTest, CurrentColorResolvesToTextColor)
	{
		ComputedStyle style;
		style.Inherited.TextColor = mocca::colors::Red;

		EXPECT_EQ(
			resolveColor(
				style.Get<StyleProperty::FillColor>(),
				style.Get<StyleProperty::TextColor>()
			),
			mocca::colors::Red
		);

		auto explicitFill = pathStyleCascade({FillColor(mocca::colors::Blue)});
		EXPECT_EQ(
			resolveColor(
				explicitFill.Get<StyleProperty::FillColor>(),
				mocca::colors::Red
			),
			mocca::colors::Blue
		);
	}

	TEST(PathStyleTest, ExplicitCurrentColorKeyword)
	{
		auto style = pathStyleCascade({
			StrokeColor(CurrentColor),
			StrokeWidth(px(2)),
		});

		const auto& stroke = style.Get<StyleProperty::StrokeColor>();
		ASSERT_TRUE(std::holds_alternative<std::uint8_t>(stroke));
		EXPECT_EQ(std::get<std::uint8_t>(stroke), CurrentColor);
	}

	TEST(PathStyleTest, FillColorInterpolatesBetweenColors)
	{
		auto mid = mocca::anim::interpolate(
			EnumValue<Color>{mocca::colors::Black},
			EnumValue<Color>{mocca::colors::White},
			0.5F
		);

		ASSERT_TRUE(std::holds_alternative<Color>(mid));
		EXPECT_EQ(
			std::get<Color>(mid),
			Color::MixOklab(mocca::colors::Black, mocca::colors::White, 0.5)
		);
	}

	TEST(PathStyleTest, CurrentColorInterpolationDiscrete)
	{
		auto early = mocca::anim::interpolate(
			EnumValue<Color>{CurrentColor},
			EnumValue<Color>{mocca::colors::Red},
			0.25F
		);
		EXPECT_TRUE(std::holds_alternative<std::uint8_t>(early));

		auto late = mocca::anim::interpolate(
			EnumValue<Color>{CurrentColor},
			EnumValue<Color>{mocca::colors::Red},
			0.75F
		);
		ASSERT_TRUE(std::holds_alternative<Color>(late));
		EXPECT_EQ(std::get<Color>(late), mocca::colors::Red);
	}

	TEST(PathStyleTest, BlendAnimatesPaintProperties)
	{
		ComputedStyle result;
		result.Blend(
			StyleProperty::FillColor,
			FillColor(mocca::colors::Black),
			FillColor(mocca::colors::White),
			0.5F
		);

		ASSERT_TRUE(
			std::holds_alternative<Color>(
				result.Get<StyleProperty::FillColor>()
			)
		);
		EXPECT_EQ(
			std::get<Color>(result.Get<StyleProperty::FillColor>()),
			Color::MixOklab(mocca::colors::Black, mocca::colors::White, 0.5)
		);

		result.Blend(
			StyleProperty::StrokeWidth,
			StrokeWidth(px(2)),
			StrokeWidth(px(6)),
			0.5F
		);
		EXPECT_EQ(result.Get<StyleProperty::StrokeWidth>(), px(4));
	}

	TEST(PathStyleTest, GroupBitsPlacePaintPropsInInheritedGroup)
	{
		EXPECT_EQ(
			GroupBitsOf[static_cast<std::size_t>(StyleProperty::FillColor)],
			InheritedGroupBit
		);
		EXPECT_EQ(
			GroupBitsOf[static_cast<std::size_t>(StyleProperty::StrokeWidth)],
			InheritedGroupBit
		);
		EXPECT_EQ(
			GroupBitsOf[static_cast<std::size_t>(StyleProperty::FillRule)],
			InheritedGroupBit
		);
	}

	TEST(PathStyleTest, StyleStoreDistinguishesPaintValues)
	{
		mocca::Application app("mocca.path.paint");
		auto& store = mocca::styles::detail::styleStore();

		ComputedStyle plain;
		ComputedStyle filled;
		filled.Set<StyleProperty::FillColor>(
			EnumValue<Color>{mocca::colors::Red}
		);

		EXPECT_NE(store.Intern(plain), store.Intern(filled));
	}
}
