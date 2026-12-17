#include "TestSupport.h"
#include "a11y/Snapshot.h"
#include "core/Hooks.h"
#include "core/Node.h"
#include "style/StyleSheet.h"
#include "yoga/YGNodeLayout.h"
#include <optional>
#include <string>
#include <vector>

namespace mtest
{
	using namespace mocca;
	using namespace mocca::styles;

	auto pathCommands(const Commands& cmds)
		-> std::vector<const gfx::cmds::DrawPathCmd*>
	{
		std::vector<const gfx::cmds::DrawPathCmd*> out;
		for (const auto& command : cmds)
		{
			if (const auto* path =
					std::get_if<gfx::cmds::DrawPathCmd>(&command))
			{
				out.push_back(path);
			}
		}
		return out;
	}

	auto paintColorOf(const gfx::cmds::DrawPathCmd& command) -> Color
	{
		return command.Paint.Color;
	}

	class PathRenderTest : public SurfaceTest
	{
	public:
		PathRenderTest() : SurfaceTest("mocca.test.pathrender")
		{
		}
	};

	TEST_F(PathRenderTest, PaintsFillWithTextColor)
	{
		auto* s = AddSurface(
			{.Width = 100, .Height = 100, .Title = "path"},
			[]() -> Element
			{ return path(PathDescriptor{.Source = "M0 0 L10 0 L10 10 Z"}); }
		);

		Tick();

		auto commands = pathCommands(commandsOf(*s));
		ASSERT_EQ(commands.size(), 1U);
		EXPECT_EQ(commands[0]->Paint.Style, gfx::PaintStyle::Fill);
		EXPECT_EQ(paintColorOf(*commands[0]), colors::Text);
		EXPECT_EQ(commands[0]->Geometry.Segments().size(), 4U);
		EXPECT_EQ(commands[0]->Geometry.Fill, gfx::FillType::Winding);
	}

	TEST_F(PathRenderTest, AcceptsBuiltGeometry)
	{
		gfx::Path shape;
		shape.MoveTo(0, 0).LineTo(10, 0).LineTo(10, 10).Close();

		auto* s = AddSurface(
			{.Width = 100, .Height = 100, .Title = "path"},
			[shape]() -> Element { return path(shape); }
		);

		Tick();

		auto commands = pathCommands(commandsOf(*s));
		ASSERT_EQ(commands.size(), 1U);
		EXPECT_EQ(commands[0]->Geometry.Segments().size(), 4U);
	}

	TEST_F(PathRenderTest, FillAndStrokeAreSeparateCommands)
	{
		auto* s = AddSurface(
			{.Width = 100, .Height = 100, .Title = "path"},
			[]() -> Element
			{
				return path(
					PathDescriptor{
						.Source = "M0 0 L10 0 L10 10 Z",
						.Style = {
							FillColor(colors::Red),
							StrokeColor(colors::Blue),
							StrokeWidth(px(2)),
							StrokeCap(StrokeCapType::Round),
							StrokeJoin(StrokeJoinType::Bevel),
						},
					}
				);
			}
		);

		Tick();

		auto commands = pathCommands(commandsOf(*s));
		ASSERT_EQ(commands.size(), 2U);

		EXPECT_EQ(commands[0]->Paint.Style, gfx::PaintStyle::Fill);
		EXPECT_EQ(paintColorOf(*commands[0]), colors::Red);

		EXPECT_EQ(commands[1]->Paint.Style, gfx::PaintStyle::Stroke);
		EXPECT_EQ(paintColorOf(*commands[1]), colors::Blue);
		EXPECT_FLOAT_EQ(commands[1]->Paint.StrokeWidth, 2.0F);
		EXPECT_EQ(commands[1]->Paint.Cap, gfx::StrokeCap::Round);
		EXPECT_EQ(commands[1]->Paint.Join, gfx::StrokeJoin::Bevel);
	}

	TEST_F(PathRenderTest, StrokeOnlyWhenFillTransparent)
	{
		auto* s = AddSurface(
			{.Width = 100, .Height = 100, .Title = "path"},
			[]() -> Element
			{
				return path(
					PathDescriptor{
						.Source = "M0 0 L10 0 L10 10 Z",
						.Style = {
							FillColor(colors::Transparent),
							StrokeColor(colors::Blue),
							StrokeWidth(px(2)),
						},
					}
				);
			}
		);

		Tick();

		auto commands = pathCommands(commandsOf(*s));
		ASSERT_EQ(commands.size(), 1U);
		EXPECT_EQ(commands[0]->Paint.Style, gfx::PaintStyle::Stroke);
	}

	TEST_F(PathRenderTest, CurrentColorFollowsInheritedTextColor)
	{
		auto* s = AddSurface(
			{.Width = 100, .Height = 100, .Title = "path"},
			[]() -> Element
			{
				return box(
					BoxDescriptor{
						.Style = {TextColor(colors::Green)},
						.Children = {
							path(
								PathDescriptor{
									.Source = "M0 0 L10 0 L10 10 Z",
								}
							),
						},
					}
				);
			}
		);

		Tick();

		auto commands = pathCommands(commandsOf(*s));
		ASSERT_EQ(commands.size(), 1U);
		EXPECT_EQ(paintColorOf(*commands[0]), colors::Green);
	}

	TEST_F(PathRenderTest, OpacityMultipliesIntoPaint)
	{
		auto* s = AddSurface(
			{.Width = 100, .Height = 100, .Title = "path"},
			[]() -> Element
			{
				return box(
					BoxDescriptor{
						.Style = {Opacity(0.5F)},
						.Children = {
							path(
								PathDescriptor{
									.Source = "M0 0 L10 0 L10 10 Z",
								}
							),
						},
					}
				);
			}
		);

		Tick();

		auto commands = pathCommands(commandsOf(*s));
		ASSERT_EQ(commands.size(), 1U);
		EXPECT_FLOAT_EQ(commands[0]->Paint.Opacity, 0.5F);
	}

	TEST_F(PathRenderTest, ViewBoxFitsIntoContentBox)
	{
		auto* s = AddSurface(
			{.Width = 100, .Height = 100, .Title = "path"},
			[]() -> Element
			{
				return box(
					BoxDescriptor{
						.Style = {FlexDirection(FlexDirections::Row)},
						.Children = {
							path(
								PathDescriptor{
									.Source = "M0 0 L10 0 L10 10 Z",
									.ViewBox =
										Rectangle{
											.X = 0,
											.Y = 0,
											.Width = 10,
											.Height = 10,
										},
									.Style = {
										Width(px(50)),
										Height(px(50)),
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
		EXPECT_FLOAT_EQ(concat->Matrix.M[0], 5.0F);
		EXPECT_FLOAT_EQ(concat->Matrix.M[1], 0.0F);
		EXPECT_FLOAT_EQ(concat->Matrix.M[2], 0.0F);
		EXPECT_FLOAT_EQ(concat->Matrix.M[3], 0.0F);
		EXPECT_FLOAT_EQ(concat->Matrix.M[4], 5.0F);
		EXPECT_FLOAT_EQ(concat->Matrix.M[5], 0.0F);
	}

	TEST_F(PathRenderTest, MeasuresOwnBounds)
	{
		auto* s = AddSurface(
			{.Width = 100, .Height = 100, .Title = "path"},
			[]() -> Element
			{
				return box(
					BoxDescriptor{
						.Style = {AlignItems(Alignment::FlexStart)},
						.Children = {
							path(
								PathDescriptor{
									.Source = "M0 0 L24 0 L24 24 L0 24 Z",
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
		auto* node = root->Children[0].get();
		EXPECT_FLOAT_EQ(YGNodeLayoutGetWidth(node->YogaNode), 24.0F);
		EXPECT_FLOAT_EQ(YGNodeLayoutGetHeight(node->YogaNode), 24.0F);
	}

	TEST_F(PathRenderTest, ViewBoxProvidesIntrinsicSizeAndAspect)
	{
		auto* s = AddSurface(
			{.Width = 100, .Height = 100, .Title = "path"},
			[]() -> Element
			{
				return box(
					BoxDescriptor{
						.Style = {AlignItems(Alignment::FlexStart)},
						.Children = {
							path(
								PathDescriptor{
									.Source = "M0 0 L10 0 L10 10 Z",
									.ViewBox =
										Rectangle{
											.X = 0,
											.Y = 0,
											.Width = 24,
											.Height = 24,
										},
									.Style = {Width(px(48))},
								}
							),
						},
					}
				);
			}
		);

		Tick();

		auto* node = s->Tree()->Children[0].get();
		EXPECT_FLOAT_EQ(YGNodeLayoutGetWidth(node->YogaNode), 48.0F);
		EXPECT_FLOAT_EQ(YGNodeLayoutGetHeight(node->YogaNode), 48.0F);
	}

	TEST_F(PathRenderTest, RebuildsGeometryWhenSourceChanges)
	{
		std::optional<mocca::StateSetter<std::string>> setSource;

		auto* s = AddSurface(
			{.Width = 100, .Height = 100, .Title = "path"},
			[&setSource]() -> Element
			{
				auto [source, set] = mocca::useState(
					std::string{"M0 0 L10 0 L10 10 Z"}
				);
				if (!setSource.has_value())
				{
					setSource.emplace(set);
				}

				return path(PathDescriptor{.Source = source});
			}
		);

		Tick();
		ASSERT_TRUE(setSource.has_value());
		{
			auto commands = pathCommands(commandsOf(*s));
			ASSERT_EQ(commands.size(), 1U);
			EXPECT_FLOAT_EQ(commands[0]->Geometry.Segments()[1].P[0].X, 10.0F);
		}

		(*setSource)(std::string{"M0 0 L20 0 L20 20 Z"});
		Tick();
		{
			auto commands = pathCommands(commandsOf(*s));
			ASSERT_EQ(commands.size(), 1U);
			EXPECT_FLOAT_EQ(commands[0]->Geometry.Segments()[1].P[0].X, 20.0F);
		}
	}

	TEST_F(PathRenderTest, KindSelectorMatchesPath)
	{
		auto* s = AddSurface(
			{.Width = 100, .Height = 100, .Title = "path"},
			[]() -> Element
			{
				return box(
					BoxDescriptor{
						.Children = {
							path(
								PathDescriptor{
									.Source = "M0 0 L10 0 L10 10 Z",
								}
							),
						},
					}
				);
			}
		);

		Tick();

		auto* node = s->Tree()->QuerySelector(Selector{"path"});
		ASSERT_NE(node, nullptr);

		StyleSheet sheet;
		ASSERT_TRUE(sheet.Add("path", {FillColor(colors::Red)}));

		StyleList resolved = sheet.Resolve(*node);
		const StyleEntry* fill = resolved.Find(StyleProperty::FillColor);
		ASSERT_NE(fill, nullptr);
		EXPECT_EQ(
			getStyleEntryValue<EnumValue<Color>>(*fill),
			(EnumValue<Color>{colors::Red})
		);
	}

	TEST_F(PathRenderTest, TaggedPathAppearsInA11yTree)
	{
		auto* s = AddSurface(
			{.Width = 100, .Height = 100, .Title = "path"},
			[]() -> Element
			{
				return path(
					PathDescriptor{
						.Source = "M0 0 L10 0 L10 10 Z",
						.A11y = mocca::a11y(mocca::aria::Role::Image, "Close"),
					}
				);
			}
		);

		Tick();

		auto snapshot = snapshotOf(*s);
		ASSERT_NE(snapshot, nullptr);
		EXPECT_EQ(countRole(*snapshot, mocca::aria::Role::Image), 1);
	}

	TEST_F(PathRenderTest, UntaggedPathDecorative)
	{
		auto* s = AddSurface(
			{.Width = 100, .Height = 100, .Title = "path"},
			[]() -> Element
			{ return path(PathDescriptor{.Source = "M0 0 L10 0 L10 10 Z"}); }
		);

		Tick();

		auto snapshot = snapshotOf(*s);
		ASSERT_NE(snapshot, nullptr);
		EXPECT_EQ(countRole(*snapshot, mocca::aria::Role::Image), 0);
	}
}
