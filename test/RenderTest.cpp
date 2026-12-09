#include "TestSupport.h"
#include "core/Hooks.h"
#include "core/Node.h"
#include "gfx/Canvas.h"

namespace mtest
{
	using RenderTest = SurfaceTest;

	TEST(CanvasDrawImage, EmitsImageCommand)
	{
		mocca::gfx::Canvas canvas;
		canvas.DrawImage(
			mocca::gfx::TextureId{.Id = 7, .Gen = 1},
			mocca::RRect{
				.Rect = {.X = 4, .Y = 8, .Width = 32, .Height = 16},
				.Radii = {.TopLeft = 2, .TopRight = 2},
			}
		);

		const auto& cmds = canvas.Commands();
		ASSERT_EQ(cmds.size(), 1U);
		const auto* image = std::get_if<mocca::gfx::cmds::DrawImageCmd>(
			&cmds.front()
		);
		ASSERT_NE(image, nullptr);
		EXPECT_EQ(image->Texture.Id, 7U);
		EXPECT_EQ(image->Texture.Gen, 1U);
		EXPECT_FLOAT_EQ(image->Dst.Rect.X, 4.0F);
		EXPECT_FLOAT_EQ(image->Dst.Rect.Width, 32.0F);
		EXPECT_FLOAT_EQ(image->Dst.Radii.TopLeft, 2.0F);
	}

	TEST_F(RenderTest, FirstTickRecordsCommands)
	{
		auto* s = AddSurface(
			{
				.Width = 200,
				.Height = 100,
				.Title = "solo",
			},
			[]() -> mocca::Element { return box(200, 100, mocca::colors::Red); }
		);

		ASSERT_NE(s, nullptr);
		EXPECT_EQ(s->Tree(), nullptr)
			<< "nothing is reconciled before the first tick";

		Tick();

		ASSERT_NE(s->Tree(), nullptr)
			<< "the tree must reconcile on the first tick";
		EXPECT_GE(rectCount(commandsOf(*s)), 1)
			<< "the first tick must record draw commands";

		Tick();
		EXPECT_GE(rectCount(commandsOf(*s)), 1)
			<< "the canvas must survive an idle frame";
	}

	TEST_F(RenderTest, CleanRepaintChangesNothing)
	{
		auto* s = AddSurface(
			{
				.Width = 120,
				.Height = 60,
				.Title = "stable",
			},
			[]() -> mocca::Element
			{ return box(120, 60, mocca::colors::Black); }
		);

		Tick();
		const size_t AfterFirst = commandsOf(*s).size();
		ASSERT_GT(AfterFirst, 0U);

		Tick(5);
		EXPECT_EQ(commandsOf(*s).size(), AfterFirst)
			<< "an unchanged tree must not accumulate commands";
	}

	TEST_F(RenderTest, ChildIsSplicedIntoParent)
	{
		auto [parent, child] = makeParentChildTree(*this);

		Tick();

		EXPECT_GE(rectCount(commandsOf(*child)), 1)
			<< "a composited child records into its own canvas";
		EXPECT_GE(rectCount(commandsOf(*parent)), 2)
			<< "the parent must splice the child's commands into its own";
	}

	TEST_F(RenderTest, ChildReachesParentInSameTick)
	{
		static std::optional<mocca::StateSetter<std::string>> setText;
		setText.reset();

		auto* parent = AddSurface(
			{
				.Width = 400,
				.Height = 300,
				.Title = "parent",
			},
			[]() -> mocca::Element { return box(400, 300, mocca::colors::Red); }
		);

		(void)AddSurface(
			{
				.Width = 100,
				.Height = 20,
				.X = 10,
				.Y = 10,
				.Title = "child",
				.Parent = parent,
			},
			[]() -> mocca::Element
			{
				auto [text, set] = mocca::useState(std::string{});
				if (!setText)
				{
					setText.emplace(set);
				}
				return boxWithText(100, 20, text);
			}
		);

		Tick();
		ASSERT_EQ(textCount(commandsOf(*parent)), 1);

		for (const char* typed : {"h", "he", "hel", "hell", "hello"})
		{
			SCOPED_TRACE(typed);
			(*setText)(std::string(typed));
			Tick();

			EXPECT_EQ(lastText(commandsOf(*parent)), typed)
				<< "the parent's canvas must carry the child's current text on "
				   "the same tick";
		}

		Tick();
		EXPECT_EQ(lastText(commandsOf(*parent)), std::string("hello"))
			<< "an idle frame must not lose or duplicate the content";
	}

	TEST_F(RenderTest, TranslateEmitsConcatWithOffset)
	{
		auto* s = AddSurface(
			{
				.Width = 100,
				.Height = 100,
				.Title = "translate",
			},
			[]() -> mocca::Element
			{
				using namespace mocca::styles;
				return mocca::box(
					mocca::BoxDescriptor{
						.Style = {
							Width(px(40)),
							Height(px(40)),
							BackgroundColor(mocca::colors::Red),
							Translate(
								Vector2Length{
									px(10),
									px(20),
								}
							),
						},
					}
				);
			}
		);

		Tick();

		const auto* concat = firstConcat(commandsOf(*s));
		ASSERT_NE(concat, nullptr);
		EXPECT_FLOAT_EQ(concat->Matrix.M[2], 10.0F);
		EXPECT_FLOAT_EQ(concat->Matrix.M[5], 20.0F);
	}

	TEST_F(RenderTest, ScaleUsesTransformOrigin)
	{
		auto* s = AddSurface(
			{
				.Width = 100,
				.Height = 100,
				.Title = "scale",
			},
			[]() -> mocca::Element
			{
				using namespace mocca::styles;
				return mocca::box(
					mocca::BoxDescriptor{
						.Style = {
							Width(px(40)),
							Height(px(40)),
							BackgroundColor(mocca::colors::Red),
							Scale(mocca::Vector2{2.0F, 2.0F}),
						},
					}
				);
			}
		);

		Tick();

		const auto* concat = firstConcat(commandsOf(*s));
		ASSERT_NE(concat, nullptr);
		EXPECT_FLOAT_EQ(concat->Matrix.M[0], 2.0F);
		EXPECT_FLOAT_EQ(concat->Matrix.M[2], -20.0F);
		EXPECT_FLOAT_EQ(concat->Matrix.M[4], 2.0F);
		EXPECT_FLOAT_EQ(concat->Matrix.M[5], -20.0F);
	}

	TEST_F(RenderTest, ScaleOriginUsesComponentSpace)
	{
		auto* s = AddSurface(
			{
				.Width = 100,
				.Height = 100,
				.Title = "scale-component-space",
			},
			[]() -> mocca::Element
			{
				using namespace mocca::styles;
				return mocca::box(
					mocca::BoxDescriptor{
						.Style =
							{
								Width(px(100)),
								Height(px(100)),
							},
						.Children = {
							mocca::box(
								mocca::BoxDescriptor{
									.Style = {
										Position(PositionType::Absolute),
										Left(px(30)),
										Top(px(20)),
										Width(px(40)),
										Height(px(40)),
										BackgroundColor(mocca::colors::Red),
										Scale(
											mocca::Vector2{
												2.0F,
												2.0F,
											}
										),
									},
								}
							),
						},
					}
				);
			}
		);

		Tick();

		const auto* concat = firstConcat(commandsOf(*s));
		ASSERT_NE(concat, nullptr);
		EXPECT_FLOAT_EQ(concat->Matrix.M[0], 2.0F);
		EXPECT_FLOAT_EQ(concat->Matrix.M[2], -50.0F);
		EXPECT_FLOAT_EQ(concat->Matrix.M[4], 2.0F);
		EXPECT_FLOAT_EQ(concat->Matrix.M[5], -40.0F);
	}

	TEST_F(RenderTest, TransformedSubtreeIsNotCulled)
	{
		auto* s = AddSurface(
			{
				.Width = 100,
				.Height = 100,
				.Title = "transform-cull",
			},
			[]() -> mocca::Element
			{
				using namespace mocca::styles;
				return mocca::box(
					mocca::BoxDescriptor{
						.Style =
							{
								Width(px(100)),
								Height(px(100)),
							},
						.Children = {
							mocca::box(
								mocca::BoxDescriptor{
									.Style = {
										Position(PositionType::Absolute),
										Left(px(200)),
										Top(px(0)),
										Width(px(10)),
										Height(px(10)),
										BackgroundColor(mocca::colors::Red),
										Translate(
											Vector2Length{
												px(-150),
												px(0),
											}
										),
									},
								}
							),
						},
					}
				);
			}
		);

		Tick();

		EXPECT_EQ(firstFillColor(commandsOf(*s)), mocca::colors::Red)
			<< "a transformed subtree must be culled in its transformed "
			   "bounds";
	}

	TEST_F(RenderTest, HitTestUsesInverseTransform)
	{
		auto* s = AddSurface(
			{
				.Width = 100,
				.Height = 100,
				.Title = "transform-hit",
			},
			[]() -> mocca::Element
			{
				using namespace mocca::styles;
				return mocca::box(
					mocca::BoxDescriptor{
						.Style =
							{
								Width(px(100)),
								Height(px(100)),
							},
						.Children = {
							mocca::box(
								mocca::BoxDescriptor{
									.Style = {
										Position(PositionType::Absolute),
										Left(px(200)),
										Top(px(0)),
										Width(px(10)),
										Height(px(10)),
										BackgroundColor(mocca::colors::Red),
										Translate(
											Vector2Length{
												.X = px(-150),
												.Y = px(0),
											}
										),
									},
								}
							),
						},
					}
				);
			}
		);

		Tick();

		auto* root = s->Tree();
		ASSERT_NE(root, nullptr);
		ASSERT_EQ(root->Children.size(), 1U);
		auto* child = root->Children.front().get();

		EXPECT_EQ(mocca::detail::Node::HitTest(root, 55.0F, 5.0F), child);
		EXPECT_EQ(mocca::detail::Node::HitTest(root, 205.0F, 5.0F), nullptr);
	}

	TEST_F(RenderTest, RoundedRectResolved)
	{
		auto* s = AddSurface(
			{
				.Width = 200,
				.Height = 100,
				.Title = "rounded",
			},
			[]() -> mocca::Element
			{
				return mocca::box(
					mocca::BoxDescriptor{
						.Style = {
							mocca::styles::Width(mocca::styles::px(100)),
							mocca::styles::Height(mocca::styles::px(40)),
							mocca::styles::BackgroundColor(mocca::colors::Red),
							mocca::styles::BorderRadius(
								mocca::styles::percent(50)
							),
						},
					}
				);
			}
		);

		Tick();

		const auto* rect = firstRRect(commandsOf(*s));
		ASSERT_NE(rect, nullptr);
		EXPECT_FLOAT_EQ(rect->Rect.Radii.TopLeft, 20.0F);
		EXPECT_FLOAT_EQ(rect->Rect.Radii.TopRight, 20.0F);
		EXPECT_FLOAT_EQ(rect->Rect.Radii.BottomRight, 20.0F);
		EXPECT_FLOAT_EQ(rect->Rect.Radii.BottomLeft, 20.0F);
	}

	TEST_F(RenderTest, BorderResolved)
	{
		auto* s = AddSurface(
			{
				.Width = 200,
				.Height = 100,
				.Title = "bordered",
			},
			[]() -> mocca::Element
			{
				return mocca::box(
					mocca::BoxDescriptor{
						.Style = {
							mocca::styles::Width(mocca::styles::px(50)),
							mocca::styles::Height(mocca::styles::px(50)),
							mocca::styles::BorderColor(mocca::colors::Red),
							mocca::styles::Border(mocca::styles::px(3)),
						},
					}
				);
			}
		);

		Tick();

		const auto* border = firstDRRect(commandsOf(*s));
		ASSERT_NE(border, nullptr);
		EXPECT_EQ(border->Paint.Color, mocca::colors::Red);
		EXPECT_FLOAT_EQ(border->Outer.Rect.X, 0.0F);
		EXPECT_FLOAT_EQ(border->Outer.Rect.Width, 50.0F);
		EXPECT_FLOAT_EQ(border->Inner.Rect.X, 3.0F);
		EXPECT_FLOAT_EQ(border->Inner.Rect.Y, 3.0F);
		EXPECT_FLOAT_EQ(border->Inner.Rect.Width, 44.0F);
		EXPECT_FLOAT_EQ(border->Inner.Rect.Height, 44.0F);
	}

	TEST_F(RenderTest, PlainBoxNoBorder)
	{
		auto* s = AddSurface(
			{
				.Width = 20,
				.Height = 20,
				.Title = "plain",
			},
			[]() -> mocca::Element { return box(20, 20, mocca::colors::Black); }
		);

		Tick();

		const auto* rect = firstRRect(commandsOf(*s));
		ASSERT_NE(rect, nullptr);
		EXPECT_EQ(rect->Paint.Color, mocca::colors::Black);
		EXPECT_FLOAT_EQ(rect->Rect.Radii.TopLeft, 0.0F);
		EXPECT_EQ(firstDRRect(commandsOf(*s)), nullptr);
	}

	TEST_F(RenderTest, SpliceIsBalancedAndFramed)
	{
		auto [parent, child] = makeParentChildTree(*this);
		(void)child;

		Tick();

		const auto& cmds = commandsOf(*parent);
		EXPECT_EQ(saveCount(cmds), restoreCount(cmds))
			<< "every Save must be matched by a Restore";
		EXPECT_GE(clipRectCount(cmds), 1)
			<< "a spliced child must be clipped to its own bounds";
		EXPECT_GE(concatCount(cmds), 1)
			<< "a spliced child must be offset by its own position";
	}

	TEST_F(RenderTest, CullsOffscreenSubtree)
	{
		auto* s = AddSurface(
			{
				.Width = 100,
				.Height = 100,
				.Title = "cull",
			},
			[]() -> mocca::Element
			{
				using namespace mocca::styles;
				return mocca::box(
					mocca::BoxDescriptor{
						.Style =
							{
								Width(px(100)),
								Height(px(100)),
							},
						.Children = {
							mocca::box(
								mocca::BoxDescriptor{
									.Style =
										{
											Width(px(10)),
											Height(px(10)),
											BackgroundColor(
												mocca::colors::Lime
											),
										},
								}
							),
							mocca::box(
								mocca::BoxDescriptor{
									.Style = {
										Position(PositionType::Absolute),
										Left(px(500)),
										Top(px(500)),
										Width(px(50)),
										Height(px(50)),
										BackgroundColor(mocca::colors::Blue),
									},
								}
							),
						},
					}
				);
			}
		);

		Tick();

		EXPECT_TRUE(rectHasColor(commandsOf(*s), mocca::colors::Lime))
			<< "onscreen child must still paint";
		EXPECT_FALSE(rectHasColor(commandsOf(*s), mocca::colors::Blue))
			<< "offscreen child subtree must be culled";
	}

	TEST_F(RenderTest, ClippingParentHidesOverflow)
	{
		auto* s = AddSurface(
			{
				.Width = 100,
				.Height = 100,
				.Title = "clip",
			},
			[]() -> mocca::Element
			{
				using namespace mocca::styles;
				return mocca::box(
					mocca::BoxDescriptor{
						.Style =
							{
								Width(px(100)),
								Height(px(100)),
								Overflow(OverflowType::Hidden),
							},
						.Children = {
							mocca::box(
								mocca::BoxDescriptor{
									.Style =
										{
											Width(px(10)),
											Height(px(10)),
											BackgroundColor(
												mocca::colors::Lime
											),
										},
								}
							),
							mocca::box(
								mocca::BoxDescriptor{
									.Style = {
										Position(PositionType::Absolute),
										Left(px(500)),
										Top(px(500)),
										Width(px(50)),
										Height(px(50)),
										BackgroundColor(mocca::colors::Blue),
									},
								}
							),
						},
					}
				);
			}
		);

		Tick();

		EXPECT_TRUE(rectHasColor(commandsOf(*s), mocca::colors::Lime))
			<< "content inside the clip must paint";
		EXPECT_FALSE(rectHasColor(commandsOf(*s), mocca::colors::Blue))
			<< "overflow beyond the clip must be culled";
	}
}