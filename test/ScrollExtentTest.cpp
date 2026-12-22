#include "TestSupport.h"
#include "core/NodeRef.h"
#include "style/StyleEnums.h"
#include "text/TextGeometry.h"
#include <string>

namespace mtest
{
	using namespace mocca::styles;

	using ScrollExtentTest = SurfaceTest;

	auto longRun(std::size_t count) -> std::string
	{
		std::string out;
		out.reserve(count);
		for (std::size_t i = 0; i < count; ++i)
		{
			out.push_back(static_cast<char>('a' + (i % 26)));
		}
		return out;
	}

	auto longWords(int count) -> std::string
	{
		std::string out;
		for (int i = 0; i < count; ++i)
		{
			out += (i == 0 ? "word" : " word");
		}
		return out;
	}

	auto label(std::string content, mocca::NodeRef* ref, const StyleList& extra = {})
		-> mocca::Element
	{
		StyleList style = {FontSize(px(16)), FlexShrink(0.0F)};
		style += extra;

		return mocca::text({
				.Style = style,
				.Content = std::move(content),
				.Ref = ref,
			}
		);
	}

	TEST_F(ScrollExtentTest, WideBoxChildGivesHorizontalExtent)
	{
		mocca::NodeRef host;
		mocca::NodeRef wide;

		auto* s = AddSurface(
			{
				.Width = 200,
				.Height = 100,
				.Title = "scroll-extent-box",
			},
			[&]() -> mocca::Element
			{
				return mocca::box({
					.Style =
						{
							Width(px(100)),
							Height(px(40)),
							Overflow(OverflowType::Scroll),
							FlexDirection(FlexDirections::Row),
						},
					.Children =
						{
							mocca::box({
								.Style =
									{
										Width(px(400)),
										Height(px(40)),
										FlexShrink(0.0F),
									},
								.Ref = &wide,
							}),
						},
					.Ref = &host,
				});
			}
		);

		ASSERT_NE(s, nullptr);
		Tick(2);

		ASSERT_TRUE(host.Valid());
		ASSERT_TRUE(wide.Valid());

		EXPECT_GE(wide.Rect().Width, 399.0F);
		EXPECT_GT(host.ScrollExtent().X, 299.0F);

		host.ScrollTo({.X = 120.0F, .Y = 0.0F});
		Tick(2);
		EXPECT_FLOAT_EQ(host.ScrollOffset().X, 120.0F);
		EXPECT_FLOAT_EQ(wide.Rect().X, host.Rect().X - 120.0F);
	}

	TEST_F(ScrollExtentTest, UnbreakableTextKeepsWidth)
	{
		mocca::NodeRef host;
		mocca::NodeRef node;
		auto content = longRun(120);

		auto* s = AddSurface(
			{
				.Width = 300,
				.Height = 120,
				.Title = "scroll-extent-run",
			},
			[&]() -> mocca::Element
			{
				return mocca::box({
						.Style =
							{
								Width(px(100)),
								Height(px(24)),
								Overflow(OverflowType::Scroll),
								FlexDirection(FlexDirections::Row),
								AlignItems(Alignment::Center),
							},
						.Children = {label(content, &node)},
						.Ref = &host,
					}
				);
			}
		);

		ASSERT_NE(s, nullptr);
		Tick(2);

		ASSERT_TRUE(node.Valid());

		auto layout = node.TextLayout();
		ASSERT_NE(layout, nullptr);

		EXPECT_EQ(layout->Lines.size(), 1U);
		EXPECT_GT(node.Rect().Width, 900.0F);
		EXPECT_GT(host.ScrollExtent().X, 800.0F);

		auto caret = node.CaretRect(
			mocca::mtext::TextPosition{
				.Offset = static_cast<std::uint32_t>(content.size()),
			}
		);
		EXPECT_GT(caret.X, host.Rect().X + 100.0F);

		node.ScrollRectIntoView(caret);
		Tick(2);
		EXPECT_GT(host.ScrollOffset().X, 0.0F);
		EXPECT_LE(host.ScrollOffset().X + 100.0F, caret.X + 1.0F);
	}

	TEST_F(ScrollExtentTest, SpacedTextNoWrapInNarrowScrollBox)
	{
		mocca::NodeRef host;
		mocca::NodeRef node;
		auto content = longWords(24);

		auto* s = AddSurface(
			{
				.Width = 300,
				.Height = 120,
				.Title = "scroll-extent-words",
			},
			[&]() -> mocca::Element
			{
				return mocca::box({
						.Style =
							{
								Width(px(100)),
								Height(px(24)),
								Overflow(OverflowType::Scroll),
								FlexDirection(FlexDirections::Row),
								AlignItems(Alignment::Center),
							},
						.Children = {label(content, &node)},
						.Ref = &host,
					}
				);
			}
		);

		ASSERT_NE(s, nullptr);
		Tick(2);

		ASSERT_TRUE(node.Valid());
		auto layout = node.TextLayout();
		ASSERT_NE(layout, nullptr);

		EXPECT_EQ(layout->Lines.size(), 1U);
		EXPECT_GT(node.Rect().Width, 900.0F);
		EXPECT_GT(host.ScrollExtent().X, 800.0F);
	}
}
