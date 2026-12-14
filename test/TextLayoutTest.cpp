#include "TestSupport.h"
#include "core/Hooks.h"
#include "core/Node.h"
#include "core/NodeRef.h"
#include "style/ComputedStyle.h"
#include "style/StyleHelpers.h"
#include "text/Measure.h"
#include "text/TextGeometry.h"
#include "text/TextLayoutBuilder.h"
#include "text/FontRegistry.h"
#include "text/TextLayout.h"
#include "text/TextShaper.h"
#include "text/Unicode.h"
#include "utils/Metrics.h"
#include <cmath>
#include <filesystem>
#include <optional>

#ifndef mc_testFont
#	define mc_testFont ""
#endif

#ifndef mc_testCjkFont
#	define mc_testCjkFont ""
#endif

namespace mtest
{
	using mocca::mtext::FontDescriptorOverrides;
	using mocca::mtext::TextLayoutStyle;
	using namespace mocca::styles;
	using namespace mocca::mtext::detail;

	auto testStyle() -> TextLayoutStyle
	{
		TextLayoutStyle style;
		style.Families = {"Test"};
		style.SizePx = 16.0F;
		return style;
	}

	auto fallbackStyle() -> TextLayoutStyle
	{
		TextLayoutStyle style = testStyle();
		style.Families = {"Test", "CJK"};
		return style;
	}

	auto totalAdvance(const ShapedText& shaped) -> int64_t
	{
		int64_t sum = 0;
		for (const auto& item : shaped.Items)
		{
			for (const auto& glyph : item.Glyphs)
			{
				sum += glyph.XAdvance;
			}
		}
		return sum;
	}

	class TextLayoutTest : public AppTest
	{
	public:
		TextLayoutTest() : AppTest("mocca.test.text")
		{
		}

	protected:
		void SetUp() override
		{
			AppTest::SetUp();
			TextShaper::PurgeCache();
			TextLayoutBuilder::PurgeCache();

			if (mc_testFont[0] == '\0')
			{
				GTEST_SKIP() << "test font path was not defined at build time";
			}

			App().Fonts().RegisterFile(
				mc_testFont,
				FontDescriptorOverrides{.Family = "Test"}
			);
			App().Fonts().RegisterFile(
				mc_testFont,
				FontDescriptorOverrides{.Family = "sans-serif"}
			);

			if (mc_testCjkFont[0] != '\0' &&
				std::filesystem::exists(mc_testCjkFont))
			{
				App().Fonts().RegisterFile(
					mc_testCjkFont,
					FontDescriptorOverrides{.Family = "CJK"}
				);
			}
		}
	};

	TEST_F(TextLayoutTest, ShapesGlyphs)
	{
		auto shaped = TextShaper::Shape("Hello", testStyle());

		ASSERT_NE(shaped, nullptr);
		EXPECT_EQ(
			shaped->StrutFace,
			App().Fonts().Match("Test", mocca::mtext::FontRequest{}).Id
		);
		EXPECT_GT(shaped->StrutUpem, 0U);
		ASSERT_EQ(shaped->Items.size(), 1U);
		EXPECT_FALSE(shaped->Items[0].Glyphs.empty());
		EXPECT_GT(totalAdvance(*shaped), 0);
		EXPECT_GT(shaped->StrutAscender, 0);
		EXPECT_GT(shaped->StrutDescender, 0);
	}

	TEST_F(TextLayoutTest, GlyphClustersInsideItem)
	{
		auto shaped = TextShaper::Shape("Hello, world", testStyle());

		ASSERT_NE(shaped, nullptr);
		ASSERT_FALSE(shaped->Items.empty());
		for (const auto& item : shaped->Items)
		{
			for (const auto& glyph : item.Glyphs)
			{
				EXPECT_GE(glyph.Cluster, item.Start);
				EXPECT_LT(glyph.Cluster, item.End);
			}
		}
	}

	TEST_F(TextLayoutTest, EmptyShapesNothing)
	{
		auto shaped = TextShaper::Shape("", testStyle());

		ASSERT_NE(shaped, nullptr);
		ASSERT_EQ(shaped->Items.size(), 1U);
		EXPECT_TRUE(shaped->Items[0].Glyphs.empty());
	}

	TEST_F(TextLayoutTest, CachedShapeReused)
	{
		auto style = testStyle();

		auto before = TextShaper::GetStats();
		auto first = TextShaper::Shape("cache me", style);
		auto afterFirst = TextShaper::GetStats();
		auto second = TextShaper::Shape("cache me", style);
		auto afterSecond = TextShaper::GetStats();

		ASSERT_NE(first, nullptr);
		EXPECT_EQ(first, second) << "same key must return same shape";
		EXPECT_EQ(afterFirst.ShapeCalls - before.ShapeCalls, 1U);
		EXPECT_EQ(second->Id, first->Id);
		EXPECT_EQ(afterSecond.ShapeHits - afterFirst.ShapeHits, 1U);
	}

	TEST_F(TextLayoutTest, UnequalShapesSeparately)
	{
		auto style = testStyle();

		auto one = TextShaper::Shape("one", style);
		auto two = TextShaper::Shape("two", style);

		ASSERT_NE(one, nullptr);
		ASSERT_NE(two, nullptr);
		EXPECT_NE(one, two);
		EXPECT_NE(one->Id, two->Id);
	}

	TEST_F(TextLayoutTest, UnknownFamilyShapesWithTheEmbeddedFallback)
	{
		auto style = testStyle();
		style.Families = {"Not Registered"};

		auto shaped = TextShaper::Shape("x", style);

		ASSERT_NE(shaped, nullptr);
		EXPECT_EQ(shaped->StrutFace, App().Fonts().DefaultFace());
		ASSERT_EQ(shaped->Items.size(), 1U);
		EXPECT_EQ(shaped->Items[0].Face, App().Fonts().DefaultFace());
		EXPECT_FALSE(shaped->Items[0].Glyphs.empty());
	}

	TEST_F(TextLayoutTest, LineOffsetAlignment)
	{
		mocca::mtext::TextLine line{.Width = 40.0F};

		EXPECT_FLOAT_EQ(line.XOffset(100.0F, TextAlignment::Start), 0.0F);
		EXPECT_FLOAT_EQ(line.XOffset(100.0F, TextAlignment::End), 60.0F);
		EXPECT_FLOAT_EQ(line.XOffset(100.0F, TextAlignment::Right), 60.0F);
		EXPECT_FLOAT_EQ(line.XOffset(100.0F, TextAlignment::Center), 30.0F);
	}

	TEST_F(TextLayoutTest, EmptyContentHasNoLines)
	{
		ComputedStyle style;

		auto layout =
			TextLayoutBuilder::ResolveTextLayout(style, "", 100.0F, true);

		ASSERT_NE(layout, nullptr);
		EXPECT_TRUE(layout->Lines.empty());
		EXPECT_FLOAT_EQ(layout->Size.X, 0.0F);
		EXPECT_FLOAT_EQ(layout->Size.Y, 0.0F);
	}

	TEST_F(TextLayoutTest, ResolveProducesLineAndRun)
	{
		ComputedStyle style;

		auto layout =
			TextLayoutBuilder::ResolveTextLayout(style, "Hello", 1000.0F, true);

		ASSERT_NE(layout, nullptr);
		ASSERT_EQ(layout->Lines.size(), 1U);
		ASSERT_EQ(layout->Runs.size(), 1U);
		EXPECT_FALSE(layout->Runs[0].Glyphs.empty());
		EXPECT_GT(layout->Runs[0].Width, 0.0F);
		EXPECT_GT(layout->Lines[0].Width, 0.0F);
		EXPECT_FLOAT_EQ(layout->Lines[0].Width, layout->Size.X);
		EXPECT_FLOAT_EQ(layout->Size.Y, layout->LineHeight);

		const mocca::mtext::TextLine& line = layout->Lines[0];
		float halfLeading = (layout->LineHeight -
							 (layout->Ascent + layout->Descent)) *
							0.5F;
		EXPECT_FLOAT_EQ(line.Baseline, halfLeading + layout->Ascent);
	}

	TEST_F(TextLayoutTest, StageMetricsCountShapeAndLayout)
	{
		using Stage = mocca::detail::Metrics::Stage;

		ComputedStyle style;
		style.Set<StyleProperty::FontSize>(px(21.0F));

		auto before = mocca::detail::Metrics::Now();
		auto layout = TextLayoutBuilder::ResolveTextLayout(
			style,
			"metrics move",
			777.0F,
			true
		);
		auto delta = mocca::detail::Metrics::Delta(before);

		ASSERT_NE(layout, nullptr);
		EXPECT_GE(delta[Stage::TextShape].Calls, 1U);
		EXPECT_GE(delta[Stage::TextLayout].Calls, 1U);
		EXPECT_GE(mocca::detail::Metrics::Millis(delta[Stage::TextShape]), 0.0);

		before = mocca::detail::Metrics::Now();
		TextLayoutBuilder::ResolveTextLayout(
			style,
			"metrics move",
			777.0F,
			true
		);
		auto cached = mocca::detail::Metrics::Delta(before);
		EXPECT_EQ(cached[Stage::TextShape].Calls, 1U);
	}

	TEST_F(TextLayoutTest, WidthScalesWithFontSize)
	{
		ComputedStyle small;
		small.Set<StyleProperty::FontSize>(px(16.0F));

		ComputedStyle large;
		large.Set<StyleProperty::FontSize>(px(32.0F));

		auto at16 =
			TextLayoutBuilder::ResolveTextLayout(small, "Hello", 1000.0F, true);
		auto at32 =
			TextLayoutBuilder::ResolveTextLayout(large, "Hello", 1000.0F, true);

		ASSERT_NE(at16, nullptr);
		ASSERT_NE(at32, nullptr);
		EXPECT_NEAR(at32->Lines[0].Width, 2.0F * at16->Lines[0].Width, 0.5F);
	}

	TEST_F(TextLayoutTest, FontSizeDoesNotReshape)
	{
		ComputedStyle small;
		small.Set<StyleProperty::FontSize>(px(16.0F));
		ComputedStyle large;
		large.Set<StyleProperty::FontSize>(px(32.0F));

		auto before = TextShaper::GetStats();
		TextLayoutBuilder::ResolveTextLayout(small, "Hello", 1000.0F, true);
		auto mids = TextShaper::GetStats();
		auto midl = TextLayoutBuilder::GetStats();
		TextLayoutBuilder::ResolveTextLayout(large, "Hello", 1000.0F, true);
		auto afterl = TextLayoutBuilder::GetStats();
		auto afters = TextShaper::GetStats();

		EXPECT_EQ(mids.ShapeCalls - before.ShapeCalls, 1U);
		EXPECT_EQ(afters.ShapeCalls - mids.ShapeCalls, 0U);
		EXPECT_EQ(afterl.LayoutBuilds - midl.LayoutBuilds, 1U);
	}

	constexpr uint32_t WghtTag = 0x77676874U;

	auto weightAxis(const mocca::mtext::FontVariationList& list)
		-> std::optional<float>
	{
		for (const auto& axis : list.Axes)
		{
			if (axis.Tag == WghtTag)
			{
				return axis.Value;
			}
		}
		return std::nullopt;
	}

	TEST_F(TextLayoutTest, WeightReachesRun)
	{
		auto style = testStyle();
		style.Request.Weight = 700.0F;

		auto shaped = TextShaper::Shape("Heavy", style);
		ASSERT_NE(shaped, nullptr);

		auto layout =
			TextLayoutBuilder::LayoutFor(shaped, style, 1000.0F, false);
		ASSERT_NE(layout, nullptr);
		ASSERT_FALSE(layout->Runs.empty());

		auto axis = weightAxis(layout->Runs[0].Variations);
		ASSERT_TRUE(axis.has_value());
		EXPECT_FLOAT_EQ(*axis, 700.0F);
	}

	TEST_F(TextLayoutTest, BolderReachesTextPipeline)
	{
		auto bolder = ComputedStyle::Cascade(
			StyleSet(StyleList{FontWeight(Bolder)}),
			ComputedStyle{}
		);
		auto explicitBold = ComputedStyle::Cascade(
			StyleSet(StyleList{FontWeight(700)}),
			ComputedStyle{}
		);

		ASSERT_FLOAT_EQ(bolder.Inherited.FontWeight.Value, 700.0F);

		auto fromKeyword = TextLayoutBuilder::ResolveTextLayout(
			bolder,
			"Heavy",
			1000.0F,
			false
		);
		auto fromNumber = TextLayoutBuilder::ResolveTextLayout(
			explicitBold,
			"Heavy",
			1000.0F,
			false
		);

		ASSERT_NE(fromKeyword, nullptr);
		ASSERT_NE(fromNumber, nullptr);
		ASSERT_FALSE(fromKeyword->Runs.empty());
		EXPECT_FLOAT_EQ(
			fromKeyword->Lines[0].Width,
			fromNumber->Lines[0].Width
		);

		auto axis = weightAxis(fromKeyword->Runs[0].Variations);
		ASSERT_TRUE(axis.has_value());
		EXPECT_FLOAT_EQ(*axis, 700.0F);
	}

	TEST_F(TextLayoutTest, FamilyWeightsPickRequestedFace)
	{
		auto& fonts = App().Fonts();
		fonts.RegisterFile(
			mc_testFont,
			FontDescriptorOverrides{
				.Family = "Weights",
				.Weight = mocca::Range<float>(300.0F),
			}
		);
		fonts.RegisterFile(
			mc_testFont,
			FontDescriptorOverrides{
				.Family = "Weights",
				.Weight = mocca::Range<float>(700.0F),
			}
		);

		auto light =
			fonts.Match("Weights", mocca::mtext::FontRequest{.Weight = 300.0F});
		auto bold =
			fonts.Match("Weights", mocca::mtext::FontRequest{.Weight = 700.0F});
		auto middle =
			fonts.Match("Weights", mocca::mtext::FontRequest{.Weight = 550.0F});

		ASSERT_TRUE(light);
		ASSERT_TRUE(bold);
		EXPECT_NE(light.Id, bold.Id);
		EXPECT_FLOAT_EQ(middle.Weight, 700.0F);

		auto style = ComputedStyle::Cascade(
			StyleSet(StyleList{FontFamily("Weights"), FontWeight(700)}),
			ComputedStyle{}
		);
		auto layout = TextLayoutBuilder::ResolveTextLayout(
			style,
			"Heavy",
			1000.0F,
			false
		);

		ASSERT_NE(layout, nullptr);
		ASSERT_FALSE(layout->Runs.empty());
		EXPECT_EQ(layout->Runs[0].Face, bold.Id);
	}

	TEST_F(TextLayoutTest, WeightPartOfShapeKey)
	{
		auto regular = testStyle();
		auto bold = testStyle();
		bold.Request.Weight = 700.0F;

		auto first = TextShaper::Shape("same text", regular);
		auto second = TextShaper::Shape("same text", bold);

		ASSERT_NE(first, nullptr);
		ASSERT_NE(second, nullptr);
		EXPECT_NE(first->Id, second->Id);
	}

	TEST_F(TextLayoutTest, WeightChangesAdvances)
	{
		auto light = testStyle();
		light.Request.Weight = 200.0F;
		auto heavy = testStyle();
		heavy.Request.Weight = 900.0F;

		auto shapedLight = TextShaper::Shape("Heavy", light);
		auto shapedHeavy = TextShaper::Shape("Heavy", heavy);

		auto lightLayout =
			TextLayoutBuilder::LayoutFor(shapedLight, light, 1000.0F, false);
		auto heavyLayout =
			TextLayoutBuilder::LayoutFor(shapedHeavy, heavy, 1000.0F, false);

		ASSERT_NE(lightLayout, nullptr);
		ASSERT_NE(heavyLayout, nullptr);
		EXPECT_GT(heavyLayout->Lines[0].Width, lightLayout->Lines[0].Width);
	}

	TEST_F(TextLayoutTest, VariationSettingsOverrideWeight)
	{
		auto style = testStyle();
		style.Request.Weight = 900.0F;
		style.Variations = mocca::styles::detail::internFontVariations(
			FontVariationsType{{
				{
					.Tag = FontTag("wght"),
					.Value = 250.0F,
				},
			}}
		);

		auto shaped = TextShaper::Shape("Heavy", style);
		ASSERT_NE(shaped, nullptr);

		auto layout =
			TextLayoutBuilder::LayoutFor(shaped, style, 1000.0F, false);
		ASSERT_NE(layout, nullptr);
		ASSERT_FALSE(layout->Runs.empty());

		auto axis = weightAxis(layout->Runs[0].Variations);
		ASSERT_TRUE(axis.has_value());
		EXPECT_FLOAT_EQ(*axis, 250.0F);
	}

	TEST_F(TextLayoutTest, WrapsAtNarrowWidth)
	{
		ComputedStyle style;

		auto layout = TextLayoutBuilder::ResolveTextLayout(
			style,
			"the quick brown fox jumps over the lazy dog",
			80.0F,
			true
		);

		ASSERT_NE(layout, nullptr);
		EXPECT_GT(layout->Lines.size(), 1U);
		for (const auto& line : layout->Lines)
		{
			EXPECT_LE(line.Width, 80.0F + 0.01F);
		}
	}

	TEST_F(TextLayoutTest, LongWordBreaksAcrossLines)
	{
		ComputedStyle style;

		auto layout = TextLayoutBuilder::ResolveTextLayout(
			style,
			"Supercalifragilisticexpialidocious",
			60.0F,
			true
		);

		ASSERT_NE(layout, nullptr);
		EXPECT_GT(layout->Lines.size(), 1U);
		for (const auto& line : layout->Lines)
		{
			ASSERT_LT(line.RunBegin, layout->Runs.size());
			EXPECT_EQ(line.RunEnd - line.RunBegin, 1U);
			EXPECT_FALSE(layout->Runs[line.RunBegin].Glyphs.empty());
		}
	}

	TEST_F(TextLayoutTest, NewlinesBreak)
	{
		ComputedStyle style;

		EXPECT_EQ(
			TextLayoutBuilder::ResolveTextLayout(style, "\n", 1000.0F, true)
				->Lines.size(),
			2U
		);
		EXPECT_EQ(
			TextLayoutBuilder::ResolveTextLayout(style, "\n\n", 1000.0F, true)
				->Lines.size(),
			3U
		);

		auto layout =
			TextLayoutBuilder::ResolveTextLayout(style, "a\nb", 1000.0F, true);
		ASSERT_EQ(layout->Lines.size(), 2U);
		EXPECT_EQ(layout->Lines[0].Start, 0U);
		EXPECT_EQ(layout->Lines[0].End, 1U);
		EXPECT_EQ(layout->Lines[1].Start, 2U);
		EXPECT_EQ(layout->Lines[1].End, 3U);
	}

	TEST_F(TextLayoutTest, TrailingSpaceHangsSoftWrap)
	{
		ComputedStyle style;

		auto measure = [&](std::string_view content) -> float
		{
			return TextLayoutBuilder::ResolveTextLayout(
					   style,
					   content,
					   1000.0F,
					   true
			)
				->Lines[0]
				.Width;
		};

		float abWidth = measure("ab");
		float widest = std::max(abWidth, measure("cd"));

		auto layout = TextLayoutBuilder::ResolveTextLayout(
			style,
			"ab cd",
			widest + 1.0F,
			true
		);

		ASSERT_EQ(layout->Lines.size(), 2U);
		EXPECT_NEAR(layout->Lines[0].Width, abWidth, 0.2F)
			<< "the hanging space must not count toward the line width";
		EXPECT_EQ(layout->Lines[0].End, 3U)
			<< "the space still belongs to the line";
		EXPECT_EQ(layout->Lines[1].Start, 3U);
	}

	TEST_F(TextLayoutTest, LineHeightNumber)
	{
		ComputedStyle style;
		style.Set<StyleProperty::FontSize>(px(18.0F));
		style.Set<StyleProperty::LineHeight>(
			mocca::styles::LineHeightType{1.5F}
		);

		auto layout =
			TextLayoutBuilder::ResolveTextLayout(style, "x", 1000.0F, true);

		ASSERT_NE(layout, nullptr);
		EXPECT_FLOAT_EQ(layout->LineHeight, 27.0F);
	}

	TEST_F(TextLayoutTest, LargeLineHeightBaseline)
	{
		ComputedStyle style;
		style.Set<StyleProperty::FontSize>(px(20.0F));
		style.Set<StyleProperty::LineHeight>(
			mocca::styles::LineHeightType{1.0F}
		);
		auto tight =
			TextLayoutBuilder::ResolveTextLayout(style, "Hi", 1000.0F, true);

		style.Set<StyleProperty::LineHeight>(
			mocca::styles::LineHeightType{2.0F}
		);
		auto loose =
			TextLayoutBuilder::ResolveTextLayout(style, "Hi", 1000.0F, true);

		ASSERT_NE(tight, nullptr);
		ASSERT_NE(loose, nullptr);
		EXPECT_FLOAT_EQ(tight->LineHeight, 20.0F);
		EXPECT_FLOAT_EQ(loose->LineHeight, 40.0F);
		EXPECT_NEAR(
			loose->Lines[0].Baseline - tight->Lines[0].Baseline,
			(loose->LineHeight - tight->LineHeight) * 0.5F,
			0.01F
		);
	}

	TEST_F(TextLayoutTest, LayoutCacheReuse)
	{
		ComputedStyle style;

		auto a = TextLayoutBuilder::ResolveTextLayout(
			style,
			"Cache me",
			120.2F,
			true
		);
		auto b = TextLayoutBuilder::ResolveTextLayout(
			style,
			"Cache me",
			120.9F,
			true
		);
		auto c = TextLayoutBuilder::ResolveTextLayout(
			style,
			"Cache me",
			121.0F,
			true
		);

		ASSERT_NE(a, nullptr);
		EXPECT_EQ(a, b) << "subpixel widths = same key";
		EXPECT_NE(a, c) << "pixel change makes new layout";
	}

	TEST_F(TextLayoutTest, MeasureMatchesShrinkWrap)
	{
		ComputedStyle style;
		std::string content = "the quick brown fox jumps over the lazy dog";

		auto reference =
			TextLayoutBuilder::ResolveTextLayout(style, content, 80.0F, true);
		ASSERT_NE(reference, nullptr);
		ASSERT_GT(reference->Lines.size(), 1U);

		mocca::detail::Node node;
		node.Kind = mocca::TextElement{.Content = content};

		YGNodeRef yoga = YGNodeNew();
		YGNodeSetContext(yoga, &node);

		YGSize measured = measureFunc(
			yoga,
			80.0F,
			YGMeasureModeAtMost,
			0.0F,
			YGMeasureModeUndefined
		);
		YGNodeFree(yoga);

		EXPECT_LE(measured.width, 80.0F);
		EXPECT_FLOAT_EQ(measured.height, std::ceil(reference->Size.Y));

		auto atMeasured = TextLayoutBuilder::ResolveTextLayout(
			style,
			content,
			measured.width,
			true
		);

		ASSERT_NE(atMeasured, nullptr);
		EXPECT_EQ(atMeasured->Lines.size(), reference->Lines.size())
			<< "a shrink-wrapped measure must not change the line count";
		EXPECT_FLOAT_EQ(atMeasured->Size.Y, reference->Size.Y);
	}

	TEST_F(TextLayoutTest, GraphemeSequencesNotSplit)
	{
		using namespace mocca::mtext;

		std::string vs16 = Unicode::Encode(0x2764) + Unicode::Encode(0xFE0F);
		std::string family = Unicode::Encode(0x1F468) +
							 Unicode::Encode(0x200D) +
							 Unicode::Encode(0x1F469) +
							 Unicode::Encode(0x200D) +
							 Unicode::Encode(0x1F467) +
							 Unicode::Encode(0x200D) + Unicode::Encode(0x1F466);

		for (const std::string& content : {vs16, family})
		{
			auto shaped = TextShaper::Shape(content, fallbackStyle());

			ASSERT_NE(shaped, nullptr);
			EXPECT_EQ(shaped->Items.size(), 1U);
			EXPECT_EQ(shaped->Items[0].Start, 0U);
			EXPECT_EQ(shaped->Items[0].End, content.size());
		}
	}

	TEST_F(TextLayoutTest, FallbackShapeCached)
	{
		auto style = fallbackStyle();

		auto before = TextShaper::GetStats();
		auto first = TextShaper::Shape("Hello 日本語", style);
		auto afterFirst = TextShaper::GetStats();
		auto second = TextShaper::Shape("Hello 日本語", style);
		auto afterSecond = TextShaper::GetStats();

		ASSERT_NE(first, nullptr);
		EXPECT_EQ(first, second);

		EXPECT_EQ(afterFirst.ShapeCalls - before.ShapeCalls, 1U);
		EXPECT_EQ(afterSecond.ShapeCalls - afterFirst.ShapeCalls, 0U);
		EXPECT_EQ(afterSecond.ShapeHits - afterFirst.ShapeHits, 1U);
	}

	TEST_F(TextLayoutTest, ItemsCoverContent)
	{
		using namespace mocca::mtext;

		std::string vs16 = Unicode::Encode(0x2764) + Unicode::Encode(0xFE0F);
		std::string family = Unicode::Encode(0x1F468) +
							 Unicode::Encode(0x200D) + Unicode::Encode(0x1F466);

		std::vector<std::string> contents{
			"Hello",
			"Hello 日本語",
			"日本語",
			"a\nb",
			"\n",
			"\n\n",
			"line\n",
			"  leading",
			"trailing  ",
			"Привет, мир",
			"مرحبا بالعالم",
			"שלום עולם",
			"你好，世界。",
			"e" + Unicode::Encode(0x0301),
			vs16,
			family,
		};

		for (const std::string& content : contents)
		{
			auto shaped = TextShaper::Shape(content, fallbackStyle());

			ASSERT_NE(shaped, nullptr);
			ASSERT_FALSE(shaped->Items.empty());

			uint32_t cursor = 0;
			for (const auto& item : shaped->Items)
			{
				EXPECT_EQ(item.Start, cursor);
				EXPECT_GT(item.End, item.Start);
				EXPECT_NE(item.Face, SIZE_MAX);
				cursor = item.End;
			}
			EXPECT_EQ(cursor, content.size());
		}
	}

	class NowrapTest : public SurfaceTest
	{
	public:
		NowrapTest() : SurfaceTest("mocca.test.nowrap")
		{
		}

	protected:
		void SetUp() override
		{
			SurfaceTest::SetUp();
			if (mc_testFont[0] == '\0')
			{
				GTEST_SKIP() << "test font path was not defined at build time";
			}
			App().Fonts().RegisterFile(
				mc_testFont,
				FontDescriptorOverrides{.Family = "sans-serif"}
			);
		}
	};

	TEST_F(NowrapTest, MaxContentTextKeepsIntrinsicWidth)
	{
		mocca::NodeRef* boxRef = nullptr;
		mocca::NodeRef* textRef = nullptr;
		std::string content = "the quick brown fox jumps over the lazy dog";

		auto* surface = AddSurface(
			{.Width = 120, .Height = 60, .Title = "nowrap"},
			[&]() -> mocca::Element
			{
				boxRef = mocca::useNode();
				textRef = mocca::useNode();
				return mocca::box(
					mocca::BoxDescriptor{
						.Style =
							{
								Width(px(120)),
								Height(px(60)),
								FlexDirection(FlexDirections::Row),
								AlignItems(Alignment::FlexStart),
								Overflow(OverflowType::Scroll),
							},
						.Children =
							{
								mocca::text(
									mocca::TextDescriptor{
										.Style =
											{
												FlexShrink(0),
												FontFamily("sans-serif"),
												FontSize(px(16)),
												Width(MaxContent),
											},
										.Content = content,
										.Ref = textRef,
									}
								),
							},
						.Ref = boxRef,
					}
				);
			}
		);
		Tick();

		ASSERT_NE(textRef, nullptr);
		ASSERT_TRUE(textRef->Valid());

		float textWidth = textRef->LayoutRect().Width;
		EXPECT_GT(textWidth, 120.0F) << "should not wrap";

		EXPECT_LE(textRef->LayoutRect().Height, 32.0F)
			<< "should stay one line tall";

		textRef->ScrollIntoView();
		EXPECT_GT(surface->Tree()->ScrollOffset.X, 0.0F) << "should scroll";
	}

	class ContentBoxTest : public SurfaceTest
	{
	public:
		ContentBoxTest() : SurfaceTest("mocca.test.contentbox")
		{
		}

	protected:
		void SetUp() override
		{
			SurfaceTest::SetUp();
			if (mc_testFont[0] == '\0')
			{
				GTEST_SKIP() << "test font path was not defined at build time";
			}
			App().Fonts().RegisterFile(
				mc_testFont,
				FontDescriptorOverrides{.Family = "sans-serif"}
			);
		}
	};

	namespace
	{
		constexpr float PaddingPx = 8.0F;
		constexpr float TextWidthPx = 80.0F;
	}

	TEST_F(ContentBoxTest, PaddedTextPaintsAtContentBox)
	{
		mocca::NodeRef* textRef = nullptr;
		std::string content = "the quick brown fox jumps over the lazy dog";

		auto* s = AddSurface(
			{.Width = 200, .Height = 200, .Title = "content-box"},
			[&]() -> mocca::Element
			{
				textRef = mocca::useNode();
				return mocca::box(
					mocca::BoxDescriptor{
						.Style =
							{
								Width(px(200)),
								Height(px(200)),
								FlexDirection(FlexDirections::Column),
								AlignItems(Alignment::FlexStart),
							},
						.Children = {
							mocca::text(
								mocca::TextDescriptor{
									.Style =
										{
											Width(px(TextWidthPx)),
											Padding(px(PaddingPx)),
											FontFamily("sans-serif"),
											FontSize(px(16)),
										},
									.Content = content,
									.Ref = textRef,
								}
							),
						},
					}
				);
			}
		);
		Tick();

		ASSERT_NE(textRef, nullptr);
		ASSERT_TRUE(textRef->Valid());

		const auto* cmd = firstText(commandsOf(*s));
		ASSERT_NE(cmd, nullptr);
		ASSERT_NE(cmd->Layout, nullptr);
		ASSERT_GT(cmd->Layout->Lines.size(), 1U) << "content must wrap";

		auto rect = textRef->LayoutRect();
		EXPECT_FLOAT_EQ(cmd->BoxWidth, rect.Width - (PaddingPx * 2.0F))
			<< "paint must use the content width";
		EXPECT_FLOAT_EQ(cmd->Position.X, rect.X + PaddingPx)
			<< "text must start after the left padding";
		EXPECT_FLOAT_EQ(cmd->Position.Y, rect.Y + PaddingPx)
			<< "text must start after the top padding";
		EXPECT_NEAR(cmd->Layout->Size.Y + (PaddingPx * 2.0F), rect.Height, 1.0F)
			<< "painted lines must match measured height";
	}

	TEST_F(ContentBoxTest, CaretAndHitTestUseContentBox)
	{
		mocca::NodeRef* textRef = nullptr;

		auto* s = AddSurface(
			{.Width = 200, .Height = 200, .Title = "content-box-caret"},
			[&]() -> mocca::Element
			{
				textRef = mocca::useNode();
				return mocca::box(
					mocca::BoxDescriptor{
						.Style =
							{
								Width(px(200)),
								Height(px(200)),
								FlexDirection(FlexDirections::Column),
								AlignItems(Alignment::FlexStart),
							},
						.Children = {
							mocca::text(
								mocca::TextDescriptor{
									.Style =
										{
											Width(px(TextWidthPx)),
											Padding(px(PaddingPx)),
											FontFamily("sans-serif"),
											FontSize(px(16)),
										},
									.Content = "hello world",
									.Ref = textRef,
								}
							),
						},
					}
				);
			}
		);
		(void)s;
		Tick();

		ASSERT_NE(textRef, nullptr);
		ASSERT_TRUE(textRef->Valid());

		auto rect = textRef->LayoutRect();
		auto caret = textRef->CaretRect(
			{.Offset = 0, .Affinity = mocca::mtext::CaretAffinity::Downstream}
		);

		EXPECT_FLOAT_EQ(caret.X, rect.X + PaddingPx);
		EXPECT_FLOAT_EQ(caret.Y, rect.Y + PaddingPx);
		EXPECT_FLOAT_EQ(caret.Width, 1.0F) << "caret is one px";
		EXPECT_GT(caret.Height, 0.0F);

		auto position = textRef->PositionAtPoint(
			{.X = rect.X + PaddingPx, .Y = rect.Y + PaddingPx}
		);
		EXPECT_EQ(position.Offset, 0U)
			<< "point at content origin must hit first character";
	}
}
