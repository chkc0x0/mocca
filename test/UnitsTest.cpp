#include "core/Application.h"
#include "text/EmbeddedFont.h"
#include "text/TextShaper.h"
#include "style/ComputedStyle.h"
#include "style/Length.h"
#include "style/StyleBuilder.h"
#include "style/StyleHelpers.h"
#include "style/UnitContext.h"
#include <array>
#include <gtest/gtest.h>
#include <variant>

namespace
{
	using namespace mocca::styles;
	using namespace mocca::styles::detail;

	void ExpectPx(const Length& actual, float expected)
	{
		EXPECT_EQ(actual.Unit, LengthUnit::Pixels);
		EXPECT_FLOAT_EQ(actual.Value, expected);
	}

	auto MakeContext() -> detail::UnitContext
	{
		detail::UnitContext ctx;
		ctx.ParentFontSize = 20.0F;
		ctx.OwnFontSize = 20.0F;
		ctx.RootFontSize = 16.0F;
		ctx.ViewportWidth = 800.0F;
		ctx.ViewportHeight = 600.0F;
		ctx.SmallViewportWidth = 400.0F;
		ctx.SmallViewportHeight = 300.0F;
		ctx.ContainerWidth = 200.0F;
		ctx.ContainerHeight = 100.0F;
		ctx.ParentFont = {
			.XHeight = 10.0F,
			.CapHeight = 14.0F,
			.ZeroAdvance = 11.0F,
			.IdeographicAdvance = 20.0F,
			.NormalLineHeight = 24.0F,
			.LineHeight = 30.0F,
		};
		ctx.OwnFont = {
			.XHeight = 12.0F,
			.CapHeight = 16.0F,
			.ZeroAdvance = 13.0F,
			.IdeographicAdvance = 20.0F,
			.NormalLineHeight = 24.0F,
			.LineHeight = 28.0F,
		};
		ctx.RootFont = {
			.XHeight = 8.0F,
			.CapHeight = 11.0F,
			.ZeroAdvance = 9.0F,
			.IdeographicAdvance = 16.0F,
			.NormalLineHeight = 19.0F,
			.LineHeight = 22.0F,
		};
		return ctx;
	}
}

TEST(UnitsTest, AbsoluteUnits)
{
	EXPECT_FLOAT_EQ(normalizeAbsolute(in(1.0F)).Value, 96.0F);
	EXPECT_FLOAT_EQ(normalizeAbsolute(cm(2.54F)).Value, 96.0F);
	EXPECT_FLOAT_EQ(normalizeAbsolute(mm(25.4F)).Value, 96.0F);
	EXPECT_FLOAT_EQ(normalizeAbsolute(q(101.6F)).Value, 96.0F);
	EXPECT_FLOAT_EQ(normalizeAbsolute(pt(72.0F)).Value, 96.0F);
	EXPECT_FLOAT_EQ(normalizeAbsolute(pc(6.0F)).Value, 96.0F);
	EXPECT_EQ(normalizeAbsolute(pc(1.0F)).Unit, LengthUnit::Pixels);
}

TEST(UnitsTest, AbsoluteUnitEntries)
{
	auto width = Width(pc(1.0F));
	ASSERT_EQ(width.Type, StyleValueType::Length);
	ExpectPx(width.Payload.Length, 16.0F);

	auto height = Height(pt(12.0F));
	ASSERT_EQ(height.Type, StyleValueType::Length);
	ExpectPx(height.Payload.Length, 16.0F);

	auto marginTop = MarginTop(pt(3.0F));
	ASSERT_EQ(marginTop.Type, StyleValueType::Length);
	ExpectPx(marginTop.Payload.Length, 4.0F);
}

TEST(UnitsTest, RelativeUnitEntries)
{
	auto width = Width(em(2.0F));
	ASSERT_EQ(width.Type, StyleValueType::Length);
	EXPECT_EQ(width.Payload.Length.Unit, LengthUnit::Em);
	EXPECT_FLOAT_EQ(width.Payload.Length.Value, 2.0F);
}

TEST(UnitsTest, UnitPredicates)
{
	EXPECT_TRUE(isAbsoluteUnit(LengthUnit::Picas));
	EXPECT_FALSE(isAbsoluteUnit(LengthUnit::Em));
	EXPECT_TRUE(isFontRelativeUnit(LengthUnit::Ch));
	EXPECT_TRUE(isFontRelativeUnit(LengthUnit::Rlh));
	EXPECT_TRUE(isRootRelativeUnit(LengthUnit::Rch));
	EXPECT_FALSE(isRootRelativeUnit(LengthUnit::Ch));
	EXPECT_TRUE(isViewportUnit(LengthUnit::Dvmin));
	EXPECT_TRUE(isViewportUnit(LengthUnit::Vb));
	EXPECT_TRUE(isContainerUnit(LengthUnit::Cqmax));
	EXPECT_TRUE(isRelativeUnit(LengthUnit::Percent));
	EXPECT_FALSE(isRelativeUnit(LengthUnit::Pixels));
}

TEST(UnitsTest, ResolvesFontViewportUnits)
{
	auto ctx = MakeContext();

	ExpectPx(resolveLength(em(2.0F), ctx), 40.0F);
	ExpectPx(resolveLength(rem(2.0F), ctx), 32.0F);
	ExpectPx(resolveLength(ex(2.0F), ctx), 24.0F);
	ExpectPx(resolveLength(cap(2.0F), ctx), 32.0F);
	ExpectPx(resolveLength(ch(2.0F), ctx), 26.0F);
	ExpectPx(resolveLength(ic(2.0F), ctx), 40.0F);
	ExpectPx(resolveLength(lh(2.0F), ctx), 56.0F);
	ExpectPx(resolveLength(rex(2.0F), ctx), 16.0F);
	ExpectPx(resolveLength(rlh(2.0F), ctx), 44.0F);

	ExpectPx(resolveLength(vw(50.0F), ctx), 400.0F);
	ExpectPx(resolveLength(vh(50.0F), ctx), 300.0F);
	ExpectPx(resolveLength(vmin(50.0F), ctx), 300.0F);
	ExpectPx(resolveLength(vmax(50.0F), ctx), 400.0F);
	ExpectPx(resolveLength(vi(50.0F), ctx), 400.0F);
	ExpectPx(resolveLength(vb(50.0F), ctx), 300.0F);
	ExpectPx(resolveLength(svw(50.0F), ctx), 200.0F);
	ExpectPx(resolveLength(svh(50.0F), ctx), 150.0F);
	ExpectPx(resolveLength(lvw(50.0F), ctx), 400.0F);
	ExpectPx(resolveLength(dvw(50.0F), ctx), 400.0F);
	ExpectPx(resolveLength(cqw(50.0F), ctx), 100.0F);
	ExpectPx(resolveLength(cqh(50.0F), ctx), 50.0F);
}

TEST(UnitsTest, ResolvesPercent)
{
	auto ctx = MakeContext();

	auto kept = resolveLength(percent(25.0F), ctx, 200.0F);
	EXPECT_EQ(kept.Unit, LengthUnit::Percent);
	EXPECT_FLOAT_EQ(kept.Value, 25.0F);

	auto resolved = resolveLength(
		percent(25.0F),
		ctx,
		200.0F,
		detail::PercentMode::Resolve
	);
	ExpectPx(resolved, 50.0F);
}

TEST(UnitsTest, ResolvesFontSizeAgainstParent)
{
	auto ctx = MakeContext();
	ctx.OwnFontSize = 40.0F;

	ExpectPx(resolveFontSize(em(2.0F), ctx), 40.0F);
	ExpectPx(resolveFontSize(percent(50.0F), ctx), 10.0F);
	ExpectPx(resolveFontSize(rem(2.0F), ctx), 32.0F);
	ExpectPx(resolveFontSize(ex(2.0F), ctx), 20.0F);
	ExpectPx(resolveFontSize(lh(2.0F), ctx), 60.0F);
	ExpectPx(resolveFontSize(vw(10.0F), ctx), 80.0F);
}

TEST(UnitsTest, PropertyUnitMetadata)
{
	static_assert(
		propertyUnitKindOf<StyleProperty::Width>() == PropertyUnitKind::Layout
	);
	static_assert(
		propertyUnitKindOf<StyleProperty::FontSize>() ==
		PropertyUnitKind::FontSize
	);
	static_assert(
		propertyUnitKindOf<StyleProperty::LineHeight>() ==
		PropertyUnitKind::OwnFontMetric
	);
	static_assert(
		propertyUnitKindOf<StyleProperty::Translate>() ==
		PropertyUnitKind::Transform
	);
	static_assert(
		propertyUnitKindOf<StyleProperty::BorderRadiusTopLeft>() ==
		PropertyUnitKind::PaintBox
	);
	static_assert(
		propertyUnitKindOf<StyleProperty::Opacity>() == PropertyUnitKind::None
	);
	EXPECT_TRUE(propertyHasLength<StyleProperty::Width>());
	EXPECT_TRUE(propertyHasLength<StyleProperty::TransformOrigin>());
	EXPECT_FALSE(propertyHasLength<StyleProperty::BackgroundColor>());
}

TEST(UnitsTest, StyleSetTracksUnitDependencies)
{
	mocca::Application app("mocca.test.units");
	StyleSet set(
		StyleList{
			Width(vw(50.0F)),
			Height(em(2.0F)),
			PaddingTop(ex(1.0F)),
			MarginLeft(rem(1.0F)),
			BorderTop(rlh(1.0F)),
			Translate(em(1.0F), ch(2.0F)),
		}
	);

	using D = StyleDependency;
	auto deps = set.Dependencies();
	EXPECT_NE(deps & static_cast<std::uint8_t>(D::Viewport), 0);
	EXPECT_NE(deps & static_cast<std::uint8_t>(D::Em), 0);
	EXPECT_NE(deps & static_cast<std::uint8_t>(D::FontMetrics), 0);
	EXPECT_NE(deps & static_cast<std::uint8_t>(D::Rem), 0);
	EXPECT_NE(deps & static_cast<std::uint8_t>(D::RootLine), 0);
}

TEST(UnitsTest, CascadeResolvesLayoutPaintTransformLengths)
{
	mocca::Application app("mocca.test.units");
	auto parent =
		ComputedStyle::Cascade(StyleList{FontSize(px(20.0F))}, ComputedStyle{});

	detail::UnitContext ctx;
	ctx.ViewportWidth = 800.0F;
	ctx.ViewportHeight = 600.0F;
	ctx.SmallViewportWidth = 800.0F;
	ctx.SmallViewportHeight = 600.0F;
	ctx.RootFontSize = 16.0F;

	auto style = ComputedStyle::Cascade(
		StyleList{
			FontSize(em(2.0F)),
			Width(em(2.0F)),
			Height(vh(50.0F)),
			PaddingLeft(rem(2.0F)),
			MarginTop(em(1.0F)),
			LineHeight(LineHeightType{percent(150.0F)}),
			LetterSpacing(EnumValue<Length>{em(1.0F)}),
			Translate(em(1.0F), percent(25.0F)),
			BorderRadiusTopLeft(percent(50.0F)),
			OutlineWidth(em(1.0F)),
			BorderTop(em(1.0F)),
		},
		parent,
		ctx
	);

	ExpectPx(style.Get<StyleProperty::FontSize>(), 40.0F);

	auto width = std::get<Length>(style.Get<StyleProperty::Width>());
	ExpectPx(width, 80.0F);

	auto height = std::get<Length>(style.Get<StyleProperty::Height>());
	ExpectPx(height, 300.0F);

	ExpectPx(style.Get<StyleProperty::PaddingLeft>(), 32.0F);
	ExpectPx(std::get<Length>(style.Get<StyleProperty::MarginTop>()), 40.0F);

	const auto& lineHeight = std::get<Length>(
		style.Get<StyleProperty::LineHeight>()
	);
	ExpectPx(lineHeight, 60.0F);

	const auto* spacing = std::get_if<Length>(
		&style.Get<StyleProperty::LetterSpacing>()
	);
	ASSERT_NE(spacing, nullptr);
	ExpectPx(*spacing, 40.0F);

	const auto& translate = style.Get<StyleProperty::Translate>();
	ExpectPx(translate.X, 40.0F);
	EXPECT_EQ(translate.Y.Unit, LengthUnit::Percent);
	EXPECT_FLOAT_EQ(translate.Y.Value, 25.0F);

	const auto& radius = style.Get<StyleProperty::BorderRadiusTopLeft>();
	EXPECT_EQ(radius.Unit, LengthUnit::Percent);
	EXPECT_FLOAT_EQ(radius.Value, 50.0F);

	ExpectPx(style.Get<StyleProperty::OutlineWidth>(), 40.0F);
	ExpectPx(style.Get<StyleProperty::BorderTop>(), 40.0F);
}

TEST(UnitsTest, CascadeKeepsLayoutPercentDynamic)
{
	auto style = ComputedStyle::Cascade(
		StyleList{Width(percent(50.0F))},
		ComputedStyle{}
	);

	auto width = std::get<Length>(style.Get<StyleProperty::Width>());
	EXPECT_EQ(width.Unit, LengthUnit::Percent);
	EXPECT_FLOAT_EQ(width.Value, 50.0F);
}

TEST(UnitsTest, FontMetricUnits)
{
	mocca::Application app("mocca.test.units");
	app.Fonts().RegisterMemory(
		mocca::mtext::detail::embeddedInterFont(),
		false,
		{.Family = "Test"}
	);

	auto parent =
		ComputedStyle::Cascade(StyleList{FontFamily("Test")}, ComputedStyle{});

	UnitContext ctx;
	ctx.ViewportWidth = 800.0F;
	ctx.ViewportHeight = 600.0F;

	auto measure = [&](float fontSize) -> std::array<float, 4>
	{
		auto style = ComputedStyle::Cascade(
			StyleList{
				FontSize(px(fontSize)),
				Width(ex(2.0F)),
				Height(ch(10.0F)),
				PaddingLeft(cap(2.0F)),
				PaddingTop(ic(2.0F)),
			},
			parent,
			ctx
		);
		return std::array<float, 4>{
			std::get<Length>(style.Get<StyleProperty::Width>()).Value,
			std::get<Length>(style.Get<StyleProperty::Height>()).Value,
			style.Get<StyleProperty::PaddingLeft>().Value,
			style.Get<StyleProperty::PaddingTop>().Value,
		};
	};

	auto small = measure(20.0F);
	auto large = measure(40.0F);

	for (std::size_t i = 0; i < small.size(); ++i)
	{
		EXPECT_GT(small[i], 0.0F);
		EXPECT_NEAR(large[i], small[i] * 2.0F, 0.01F);
	}
}

TEST(UnitsTest, LineHeightUnits)
{
	mocca::Application app("mocca.test.units");
	app.Fonts().RegisterMemory(
		mocca::mtext::detail::embeddedInterFont(),
		false,
		{.Family = "Test"}
	);

	UnitContext ctx;
	ctx.ViewportWidth = 800.0F;
	ctx.ViewportHeight = 600.0F;
	ctx.RootFont.LineHeight = 24.0F;

	auto style = ComputedStyle::Cascade(
		StyleList{
			FontFamily("Test"),
			FontSize(px(20.0F)),
			LineHeight(px(30.0F)),
			Width(lh(2.0F)),
			Height(rlh(2.0F)),
		},
		ComputedStyle{},
		ctx
	);

	ExpectPx(std::get<Length>(style.Get<StyleProperty::Width>()), 60.0F);
	ExpectPx(std::get<Length>(style.Get<StyleProperty::Height>()), 48.0F);
}

TEST(UnitsTest, LineHeightUnitInLineHeight)
{
	mocca::Application app("mocca.test.units");
	app.Fonts().RegisterMemory(
		mocca::mtext::detail::embeddedInterFont(),
		false,
		{.Family = "Test"}
	);

	UnitContext ctx;
	ctx.ViewportWidth = 800.0F;
	ctx.ViewportHeight = 600.0F;

	auto parent = ComputedStyle::Cascade(
		StyleList{
			FontFamily("Test"),
			FontSize(px(20.0F)),
			LineHeight(px(30.0F)),
		},
		ComputedStyle{},
		ctx
	);

	ctx.ParentFont = mocca::mtext::detail::TextShaper::ResolveFontMetrics(
		parent,
		parent.Inherited.FontSize.Value
	);
	ctx.ParentFont.LineHeight = 30.0F;

	auto child = ComputedStyle::Cascade(
		StyleList{
			FontSize(px(20.0F)),
			LineHeight(LineHeightType{lh(2.0F)}),
		},
		parent,
		ctx
	);

	const auto& lineHeight = std::get<Length>(
		child.Get<StyleProperty::LineHeight>()
	);
	ExpectPx(lineHeight, 60.0F);
}
