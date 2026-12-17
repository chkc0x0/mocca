#include "TestSupport.h"
#include "core/Hooks.h"
#include "core/Node.h"
#include "core/NodeRef.h"
#include "style/StyleEnums.h"
#include "widgets/ScrollArea.h"
#include <vector>

namespace mtest
{
	using namespace mocca::styles;

	using ScrollAreaTest = SurfaceTest;

	struct ScrollRefs
	{
		mocca::NodeRef Viewport;
		mocca::NodeRef Scrollbar;
		mocca::NodeRef Thumb;
		mocca::NodeRef Content;
	};

	auto rows(int count, float height) -> std::vector<mocca::Element>
	{
		std::vector<mocca::Element> out;
		out.reserve(static_cast<std::size_t>(count));

		for (int i = 0; i < count; ++i)
		{
			out.push_back(
				mocca::box(
					mocca::BoxDescriptor{
						.Style = {
							Height(px(height)),
							FlexShrink(0.0F),
						},
					}
				)
			);
		}

		return out;
	}

	auto scrollArea(
		ScrollRefs& refs,
		int rowCount,
		float rowHeight = 40.0F,
		mocca::widgets::ScrollAreaType type =
			mocca::widgets::ScrollAreaType::Auto
	) -> mocca::Element
	{
		using mocca::widgets::ScrollArea;

		return ScrollArea({
			.Style =
				{
					Width(px(100)),
					Height(px(200)),
				},
			.Type = type,
			.Children = {
				ScrollArea.Viewport({
					.Ref = &refs.Viewport,
					.Children =
						{
							ScrollArea.Content({
								.Ref = &refs.Content,
								.Children = rows(rowCount, rowHeight),
							}),
						},
				}),
				ScrollArea.Scrollbar({
					.Ref = &refs.Scrollbar,
					.Children = {
						ScrollArea.Thumb({.Ref = &refs.Thumb}),
					},
				}),
			},
		});
	}

	auto addArea(
		ScrollAreaTest& test,
		ScrollRefs& refs,
		int rowCount,
		float rowHeight = 40.0F,
		mocca::widgets::ScrollAreaType type =
			mocca::widgets::ScrollAreaType::Auto
	) -> mocca::Surface*
	{
		return test.AddSurface(
			{
				.Width = 100,
				.Height = 200,
				.Title = "scroll-area",
			},
			[&refs, rowCount, rowHeight, type]() -> mocca::Element
			{ return scrollArea(refs, rowCount, rowHeight, type); }
		);
	}

	TEST_F(ScrollAreaTest, ViewportOverflowsWithContent)
	{
		ScrollRefs refs;
		auto* s = addArea(*this, refs, 20);

		Tick();

		ASSERT_NE(s->Tree(), nullptr);
		ASSERT_TRUE(refs.Viewport.Valid());

		EXPECT_FLOAT_EQ(refs.Viewport.Rect().Height, 200.0F);
		EXPECT_FLOAT_EQ(refs.Viewport.ScrollExtent().Y, 600.0F);
		EXPECT_FLOAT_EQ(refs.Content.Rect().Height, 800.0F);
	}

	TEST_F(ScrollAreaTest, ThumbTracksViewport)
	{
		ScrollRefs refs;
		auto* s = addArea(*this, refs, 20);

		Tick();

		ASSERT_TRUE(refs.Thumb.Valid());

		mocca::Rectangle start = refs.Thumb.Rect();
		EXPECT_NEAR(start.Height, 49.0F, 1.5F);
		EXPECT_FLOAT_EQ(start.Y, 2.0F);

		mtest::InputSequence{}.Scroll(50.0F, 100.0F, 0.0F, -100.0F).Flush(*s);
		Tick();

		EXPECT_GT(refs.Viewport.ScrollOffset().Y, 0.0F);

		mocca::Rectangle moved = refs.Thumb.Rect();
		EXPECT_GT(moved.Y, start.Y);
		EXPECT_FLOAT_EQ(moved.Height, start.Height);
	}

	TEST_F(ScrollAreaTest, ThumbEndsWhereTrackEnds)
	{
		ScrollRefs refs;
		auto* s = addArea(*this, refs, 20);

		Tick();

		mtest::InputSequence{}.Scroll(50.0F, 100.0F, 0.0F, -10000.0F).Flush(*s);
		Tick();

		EXPECT_FLOAT_EQ(refs.Viewport.ScrollOffset().Y, 600.0F);

		mocca::Rectangle thumb = refs.Thumb.Rect();
		mocca::Rectangle bar = refs.Scrollbar.Rect();

		EXPECT_FLOAT_EQ(thumb.Y + thumb.Height, bar.Y + bar.Height);
	}

	TEST_F(ScrollAreaTest, DraggingThumbScrolls)
	{
		ScrollRefs refs;
		auto* s = addArea(*this, refs, 20);

		Tick();

		mocca::Rectangle thumb = refs.Thumb.Rect();
		float x = thumb.X + (thumb.Width * 0.5F);
		float y = thumb.Y + (thumb.Height * 0.5F);

		mtest::drag(*s, x, y, x, y + 50.0F, 0, 4);
		Tick();

		EXPECT_NEAR(refs.Viewport.ScrollOffset().Y, 200.0F, 20.0F);
	}

	TEST_F(ScrollAreaTest, DraggingPastEndStops)
	{
		ScrollRefs refs;
		auto* s = addArea(*this, refs, 20);

		Tick();

		mocca::Rectangle thumb = refs.Thumb.Rect();
		float x = thumb.X + (thumb.Width * 0.5F);
		float y = thumb.Y + (thumb.Height * 0.5F);

		mtest::drag(*s, x, y, x, y + 1000.0F, 0, 8);
		Tick();

		EXPECT_FLOAT_EQ(refs.Viewport.ScrollOffset().Y, 600.0F);
	}

	TEST_F(ScrollAreaTest, TrackPressPages)
	{
		ScrollRefs refs;
		auto* s = addArea(*this, refs, 20);

		Tick();

		mocca::Rectangle bar = refs.Scrollbar.Rect();
		float x = bar.X + (bar.Width * 0.5F);
		mtest::click(*s, x, bar.Y + (bar.Height * 0.6F));
		Tick();

		EXPECT_NEAR(refs.Viewport.ScrollOffset().Y, 170.0F, 20.0F);
	}

	TEST_F(ScrollAreaTest, HorizontalThumbFollowsAxis)
	{
		mocca::NodeRef viewport;
		mocca::NodeRef thumb;

		AddSurface(
			{
				.Width = 200,
				.Height = 100,
				.Title = "scroll-area-x",
			},
			[&viewport, &thumb]() -> mocca::Element
			{
				using mocca::widgets::ScrollArea;
				using mocca::widgets::ScrollbarOrientation;

				return mocca::box({
					.Style =
						{
							Width(px(200)),
							Height(px(100)),
							FlexDirection(FlexDirections::Column),
						},
					.Children = {
						ScrollArea({
							.Style = {Width(px(200)), Height(px(100))},
							.Children = {
								ScrollArea.Viewport({
									.Ref = &viewport,
									.Children =
										{
											ScrollArea.Content({
												.Style = {Width(px(600))},
												.Children = {rows(1, 20.0F)},
											}),
										},
								}),
								ScrollArea.Scrollbar({
									.Orientation =
										ScrollbarOrientation::Horizontal,
									.Children =
										{ScrollArea.Thumb({.Ref = &thumb})},
								}),
							},
						}),
					},
				});
			}
		);

		Tick();

		ASSERT_TRUE(thumb.Valid());
		EXPECT_FLOAT_EQ(viewport.ScrollExtent().X, 400.0F);

		mocca::Rectangle before = thumb.Rect();
		EXPECT_GT(before.Width, 0.0F);

		viewport.ScrollTo({.X = 200.0F, .Y = 0.0F});
		Tick();

		EXPECT_GT(thumb.Rect().X, before.X);
	}

	TEST_F(ScrollAreaTest, HoverShowsScrollbar)
	{
		ScrollRefs refs;
		auto* s = addArea(
			*this,
			refs,
			20,
			40.0F,
			mocca::widgets::ScrollAreaType::Hover
		);

		Tick();

		mocca::Rectangle bar = refs.Scrollbar.Rect();
		float x = bar.X + (bar.Width * 0.5F);

		mtest::click(*s, x, bar.Y + (bar.Height * 0.6F));
		Tick();
		EXPECT_FLOAT_EQ(refs.Viewport.ScrollOffset().Y, 0.0F);

		mtest::InputSequence{}.Move(20.0F, 100.0F).Flush(*s);
		Tick();

		mtest::click(*s, x, bar.Y + (bar.Height * 0.6F));
		Tick();

		EXPECT_GT(refs.Viewport.ScrollOffset().Y, 0.0F);
	}

	TEST_F(ScrollAreaTest, FittingContentHasNoThumb)
	{
		ScrollRefs refs;
		addArea(*this, refs, 2);

		Tick();

		EXPECT_FLOAT_EQ(refs.Viewport.ScrollExtent().Y, 0.0F);

		EXPECT_LE(refs.Thumb.Rect().Height, 0.5F);
	}

	TEST_F(ScrollAreaTest, ViewportScrollsFromKeyboard)
	{
		ScrollRefs refs;
		auto* s = addArea(*this, refs, 20);

		Tick();

		refs.Viewport.Focus();
		Tick();

		mtest::pressKey(*s, mocca::KeyCode::Down);
		Tick();

		EXPECT_FLOAT_EQ(refs.Viewport.ScrollOffset().Y, 40.0F);

		mtest::pressKey(*s, mocca::KeyCode::End);
		Tick();

		EXPECT_FLOAT_EQ(refs.Viewport.ScrollOffset().Y, 600.0F);
	}

	TEST_F(ScrollAreaTest, ScrollToFromNodeRef)
	{
		ScrollRefs refs;
		addArea(*this, refs, 20);

		Tick();

		refs.Viewport.ScrollTo({.X = 0.0F, .Y = 120.0F});
		Tick();

		EXPECT_FLOAT_EQ(refs.Viewport.ScrollOffset().Y, 120.0F);

		refs.Viewport.ScrollBy({.X = 0.0F, .Y = 1000.0F});
		EXPECT_FLOAT_EQ(refs.Viewport.ScrollOffset().Y, 600.0F);
	}

	TEST_F(ScrollAreaTest, EffectLoop)
	{
		ScrollRefs refs;
		auto* s = addArea(*this, refs, 60);

		Tick();

		for (int i = 0; i < 40; ++i)
		{
			mtest::InputSequence{}.Scroll(50.0F, 100.0F, 0.0F, -1.0F).Flush(*s);
			Tick();
		}

		EXPECT_GT(refs.Viewport.ScrollOffset().Y, 0.0F);
		EXPECT_FALSE(Saw("effects have set state"));
	}

	TEST_F(ScrollAreaTest, EffectLoopWarns)
	{
		mocca::NodeRef* node = nullptr;
		int renders = 0;

		AddSurface(
			{
				.Width = 100,
				.Height = 100,
				.Title = "effect-loop",
			},
			[&node, &renders]() -> mocca::Element
			{
				node = mocca::useNode();
				renders++;
				auto [value, setValue] = mocca::useState(0);

				mocca::useEffect(
					[setValue]() -> void
					{ setValue([](int v) -> int { return v + 1; }); }
				);

				return mocca::box({
					.Style = {Width(px(10)), Height(px(10))},
					.Ref = node,
				});
			}
		);

		Tick(30);

		EXPECT_TRUE(Saw("effects have set state"));
	}

	TEST_F(ScrollAreaTest, ScrollEventFiresOnScrollingNode)
	{
		mocca::NodeRef* scrollable = nullptr;
		int fired = 0;
		mocca::ScrollEvent seen{};

		auto* s = AddSurface(
			{
				.Width = 100,
				.Height = 100,
				.Title = "scroll-events",
			},
			[&scrollable, &fired, &seen]() -> mocca::Element
			{
				scrollable = mocca::useNode();

				return mocca::box(
					mocca::BoxDescriptor{
						.Style =
							{
								Width(px(100)),
								Height(px(100)),
								FlexDirection(FlexDirections::Column),
								Overflow(OverflowType::Scroll),
							},
						.Events = mocca::on(
							mocca::events::Scroll,
							[&fired, &seen](mocca::ScrollEvent& ev) -> void
							{
								fired++;
								seen = ev;
							}
						),
						.Children = {rows(4, 50.0F)},
					}
				);
			}
		);

		Tick();

		ASSERT_NE(scrollable, nullptr);
		EXPECT_EQ(fired, 0);

		mtest::InputSequence{}.Scroll(50.0F, 50.0F, 0.0F, -100.0F).Flush(*s);
		Tick();

		EXPECT_GT(fired, 0);
		EXPECT_GT(seen.OffsetY, 0.0F);
		EXPECT_FLOAT_EQ(seen.ContentHeight, 200.0F);
		EXPECT_FLOAT_EQ(seen.MaxY, 100.0F);
	}
}
