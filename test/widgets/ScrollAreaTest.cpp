#include "TestSupport.h"
#include "behaviors/Gesture.h"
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

	TEST_F(ScrollAreaTest, TouchDragScrollsViewport)
	{
		ScrollRefs refs;
		auto* s = addArea(*this, refs, 20);
		Tick();

		mtest::InputSequence{}.TouchDown(40.0F, 150.0F, 1).Flush(*s);
		mtest::InputSequence{}.TouchMove(40.0F, 120.0F, 1).Flush(*s);
		Tick(0.016F, 1);
		EXPECT_NEAR(refs.Viewport.ScrollOffset().Y, 30.0F, 1.0F);
		EXPECT_NEAR(refs.Viewport.ScrollOffset().X, 0.0F, 0.5F);

		mtest::InputSequence{}.TouchMove(40.0F, 90.0F, 1).Flush(*s);
		EXPECT_NEAR(refs.Viewport.ScrollOffset().Y, 60.0F, 1.0F);
		Tick(0.12F, 1);

		mtest::InputSequence{}.TouchUp(40.0F, 90.0F, 1).Flush(*s);
		Tick();
		EXPECT_NEAR(refs.Viewport.ScrollOffset().Y, 60.0F, 1.0F);
	}

	TEST_F(ScrollAreaTest, TouchFlingCoastsAndClamps)
	{
		ScrollRefs refs;
		auto* s = addArea(*this, refs, 20);
		Tick();

		mtest::InputSequence{}.TouchDown(40.0F, 150.0F, 1).Flush(*s);
		Tick(0.02F, 1);
		mtest::InputSequence{}.TouchMove(40.0F, 120.0F, 1).Flush(*s);
		mtest::InputSequence{}.TouchUp(40.0F, 120.0F, 1).Flush(*s);

		float release = refs.Viewport.ScrollOffset().Y;
		EXPECT_NEAR(release, 30.0F, 1.0F);
		Tick(0.016F, 6);
		float coasting = refs.Viewport.ScrollOffset().Y;
		EXPECT_GT(coasting, release + 10.0F);

		Tick(0.016F, 300);
		float coasted = refs.Viewport.ScrollOffset().Y;
		EXPECT_GT(coasted, release + 50.0F);
		EXPECT_LE(coasted, 600.0F);
		EXPECT_GE(coasted, 0.0F);
	}

	TEST_F(ScrollAreaTest, TouchCancelKeepsOffset)
	{
		ScrollRefs refs;
		auto* s = addArea(*this, refs, 20);
		Tick();

		mtest::InputSequence{}.TouchDown(40.0F, 150.0F, 1).Flush(*s);
		mtest::InputSequence{}.TouchMove(40.0F, 110.0F, 1).Flush(*s);
		EXPECT_NEAR(refs.Viewport.ScrollOffset().Y, 40.0F, 1.0F);

		mtest::InputSequence{}.TouchCancel(40.0F, 110.0F, 1).Flush(*s);
		Tick(0.016F, 60);
		EXPECT_NEAR(refs.Viewport.ScrollOffset().Y, 40.0F, 1.0F);
	}

	struct ChildPanProbe
	{
		mocca::NodeRef Viewport;
		mocca::NodeRef Box;
		std::optional<mocca::anim::MotionValue<mocca::Vector2>> Offset;
	};
	ChildPanProbe childPanProbe;

	auto childPanBox() -> mocca::Element
	{
		mocca::behaviors::DragOptions opts;
		opts.Ref = &childPanProbe.Box;
		opts.Threshold = 4.0F;
		opts.Momentum = false;
		auto drag = mocca::behaviors::useDrag(opts);
		childPanProbe.Offset = drag.Offset;

		return mocca::box({
			.Style =
				{
					Width(px(80)),
					Height(px(80)),
					FlexShrink(0.0F),
					BackgroundColor(mocca::colors::Red),
				},
			.Events = std::move(drag.Events),
			.Ref = &childPanProbe.Box,
		});
	}

	auto childPanScrollArea() -> mocca::Element
	{
		using mocca::widgets::ScrollArea;

		std::vector<mocca::Element> content;
		content.push_back(
			mocca::component(
				mocca::ComponentFn{
					[]() -> mocca::Element { return childPanBox(); }
				}
			)
		);
		for (auto& row : rows(10, 40.0F))
		{
			content.push_back(std::move(row));
		}

		return ScrollArea({
			.Style =
				{
					Width(px(100)),
					Height(px(200)),
				},
			.Type = mocca::widgets::ScrollAreaType::Auto,
			.Children = {
				ScrollArea.Viewport({
					.Ref = &childPanProbe.Viewport,
					.Children = {
						ScrollArea.Content({
							.Children = std::move(content),
						}),
					},
				}),
			},
		});
	}

	TEST_F(ScrollAreaTest, ChildPanClaimsTouchBeforeScroll)
	{
		childPanProbe = {};
		auto* s = AddSurface(
			{
				.Width = 100,
				.Height = 200,
				.Title = "scroll-child-pan",
			},
			[]() -> mocca::Element { return childPanScrollArea(); }
		);
		Tick();
		ASSERT_TRUE(childPanProbe.Box.Valid());
		ASSERT_TRUE(childPanProbe.Viewport.Valid());
		ASSERT_TRUE(childPanProbe.Offset.has_value());

		mtest::InputSequence{}.TouchDown(30.0F, 30.0F, 1).Flush(*s);
		mtest::InputSequence{}.TouchMove(40.0F, 10.0F, 1).Flush(*s);
		EXPECT_NEAR(childPanProbe.Offset->Get().Y, -20.0F, 1.0F);
		EXPECT_NEAR(childPanProbe.Viewport.ScrollOffset().Y, 0.0F, 0.5F);

		mtest::InputSequence{}.TouchUp(40.0F, 10.0F, 1).Flush(*s);
		Tick();
		EXPECT_NEAR(childPanProbe.Offset->Get().Y, -20.0F, 1.0F);
		EXPECT_NEAR(childPanProbe.Viewport.ScrollOffset().Y, 0.0F, 0.5F);
	}

	struct NestedRefs
	{
		mocca::NodeRef Outer;
		mocca::NodeRef Inner;
	};

	auto innerArea(NestedRefs& refs, unsigned rowCount) -> mocca::Element
	{
		using mocca::widgets::ScrollArea;

		return ScrollArea({
			.Style = {Width(px(100)), Height(px(100))},
			.Type = mocca::widgets::ScrollAreaType::Auto,
			.Children = {
				ScrollArea.Viewport({
					.Ref = &refs.Inner,
					.Children = {
						ScrollArea.Content({
							.Children = rows(static_cast<int>(rowCount), 40.0F),
						}),
					},
				}),
			},
		});
	}

	auto nestedArea(NestedRefs& refs, unsigned rowCount) -> mocca::Element
	{
		using mocca::widgets::ScrollArea;

		return ScrollArea({
			.Style = {Width(px(100)), Height(px(200))},
			.Type = mocca::widgets::ScrollAreaType::Auto,
			.Children = {
				ScrollArea.Viewport({
					.Ref = &refs.Outer,
					.Children = {
						ScrollArea.Content({
							.Children = {innerArea(refs, rowCount)},
						}),
					},
				}),
			},
		});
	}

	TEST_F(ScrollAreaTest, ContentExtentIgnoresNestedScrollOverflow)
	{
		NestedRefs refs;
		AddSurface(
			{
				.Width = 100,
				.Height = 200,
				.Title = "scroll-nested-extent",
			},
			[&refs]() -> mocca::Element { return nestedArea(refs, 30); }
		);
		Tick();

		ASSERT_TRUE(refs.Inner.Valid());
		ASSERT_TRUE(refs.Outer.Valid());

		EXPECT_FLOAT_EQ(refs.Inner.ScrollExtent().Y, 1100.0F);

		EXPECT_LE(refs.Outer.ScrollExtent().Y, 0.5F);
	}

	TEST_F(ScrollAreaTest, ContentExtentSkipsDisplayNoneSubtrees)
	{
		mocca::NodeRef viewport;

		AddSurface(
			{
				.Width = 100,
				.Height = 200,
				.Title = "scroll-display-none-extent",
			},
			[&viewport]() -> mocca::Element
			{
				using mocca::widgets::ScrollArea;

				return ScrollArea({
					.Style = {Width(px(100)), Height(px(200))},
					.Type = mocca::widgets::ScrollAreaType::Auto,
					.Children = {
						ScrollArea.Viewport({
							.Ref = &viewport,
							.Children = {
								ScrollArea.Content({
									.Children = {
										mocca::box({
											.Style =
												{
													Height(px(20)),
													FlexShrink(0.0F),
												},
										}),
										mocca::box({
											.Style = {
												Height(px(400)),
												Display(DisplayType::None),
											},
										}),
									},
								}),
							},
						}),
					},
				});
			}
		);
		Tick();

		ASSERT_TRUE(viewport.Valid());
		EXPECT_LE(viewport.ScrollExtent().Y, 0.5F);
	}

	TEST_F(ScrollAreaTest, WheelOverTrackScrollsViewport)
	{
		ScrollRefs refs;
		auto* s = addArea(*this, refs, 20);
		Tick();

		mocca::Rectangle bar = refs.Scrollbar.Rect();
		float x = bar.X + (bar.Width * 0.5F);
		float y = bar.Y + bar.Height - 4.0F;

		mtest::InputSequence{}.Scroll(x, y, 0.0F, -6.25F).Flush(*s);
		Tick();

		EXPECT_NEAR(refs.Viewport.ScrollOffset().Y, 100.0F, 1.0F);
	}

	TEST_F(ScrollAreaTest, WheelOverThumbScrollsViewport)
	{
		ScrollRefs refs;
		auto* s = addArea(*this, refs, 20);
		Tick();

		mocca::Rectangle thumb = refs.Thumb.Rect();
		float x = thumb.X + (thumb.Width * 0.5F);
		float y = thumb.Y + (thumb.Height * 0.5F);

		mtest::InputSequence{}.Scroll(x, y, 0.0F, -6.25F).Flush(*s);
		Tick();

		EXPECT_NEAR(refs.Viewport.ScrollOffset().Y, 100.0F, 1.0F);
	}

	TEST_F(ScrollAreaTest, WheelOffAreaStillIgnoresOutside)
	{
		ScrollRefs refs;
		auto* s = addArea(*this, refs, 20);
		Tick();

		mtest::InputSequence{}.Scroll(400.0F, 400.0F, 0.0F, -6.25F).Flush(*s);
		Tick();

		EXPECT_FLOAT_EQ(refs.Viewport.ScrollOffset().Y, 0.0F);
	}

	TEST_F(ScrollAreaTest, TwoAxisScrollbarsKeepOrientation)
	{
		mocca::NodeRef viewport;
		mocca::NodeRef verticalBar;
		mocca::NodeRef horizontalBar;
		mocca::NodeRef verticalThumb;
		mocca::NodeRef horizontalThumb;

		auto* s = AddSurface(
			{
				.Width = 200,
				.Height = 200,
				.Title = "scroll-two-axis",
			},
			[&viewport,
			 &verticalBar,
			 &horizontalBar,
			 &verticalThumb,
			 &horizontalThumb]() -> mocca::Element
			{
				using mocca::widgets::ScrollArea;
				using mocca::widgets::ScrollbarOrientation;

				return ScrollArea({
					.Style = {Width(px(200)), Height(px(200))},
					.Type = mocca::widgets::ScrollAreaType::Auto,
					.Children = {
						ScrollArea.Viewport({
							.Ref = &viewport,
							.Children =
								{
									ScrollArea.Content({
										.Style = {Width(px(600))},
										.Children = rows(20, 40.0F),
									}),
								},
						}),
						ScrollArea.Scrollbar({
							.Ref = &verticalBar,
							.Children =
								{ScrollArea.Thumb({.Ref = &verticalThumb})},
						}),
						ScrollArea.Scrollbar({
							.Ref = &horizontalBar,
							.Orientation = ScrollbarOrientation::Horizontal,
							.Children = {
								ScrollArea.Thumb({.Ref = &horizontalThumb}),
							},
						}),
					},
				});
			}
		);
		Tick();

		ASSERT_TRUE(verticalThumb.Valid());
		ASSERT_TRUE(horizontalThumb.Valid());

		mocca::Rectangle v = verticalThumb.Rect();
		mocca::Rectangle h = horizontalThumb.Rect();

		EXPECT_NEAR(v.Width, verticalBar.Rect().Width, 0.5F);
		EXPECT_NEAR(h.Height, horizontalBar.Rect().Height, 0.5F);
		EXPECT_GT(v.Height, v.Width);
		EXPECT_GT(h.Width, h.Height);
		EXPECT_GT(h.Width, 24.0F);

		viewport.ScrollTo({.X = 200.0F, .Y = 0.0F});
		Tick();

		EXPECT_GT(horizontalThumb.Rect().X, h.X);
		EXPECT_FLOAT_EQ(horizontalThumb.Rect().Y, h.Y);
		EXPECT_FLOAT_EQ(verticalThumb.Rect().Y, v.Y);

		viewport.ScrollTo({});
		Tick();

		mocca::Rectangle thumb = verticalThumb.Rect();
		float x = thumb.X + (thumb.Width * 0.5F);
		float y = thumb.Y + (thumb.Height * 0.5F);
		mtest::drag(*s, x, y, x, y + 40.0F, 0, 4);
		Tick();

		EXPECT_GT(viewport.ScrollOffset().Y, 0.0F);
		EXPECT_FLOAT_EQ(viewport.ScrollOffset().X, 0.0F);
	}

	TEST_F(ScrollAreaTest, ThumbTracksOffsetWithinOneTick)
	{
		ScrollRefs refs;
		auto* s = addArea(*this, refs, 20);
		Tick();

		mtest::InputSequence{}.Scroll(50.0F, 100.0F, 0.0F, -6.25F).Flush(*s);
		Tick();

		float offset = refs.Viewport.ScrollOffset().Y;
		EXPECT_NEAR(offset, 100.0F, 1.0F);

		mocca::Rectangle bar = refs.Scrollbar.Rect();
		float track = bar.Height - 4.0F;
		float length = std::clamp(track * (200.0F / 800.0F), 24.0F, track);
		float expected = bar.Y + 2.0F + ((track - length) * (offset / 600.0F));

		EXPECT_NEAR(refs.Thumb.Rect().Y, expected, 1.0F);
	}
}
