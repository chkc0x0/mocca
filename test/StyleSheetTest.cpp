#include "TestSupport.h"
#include "widgets/ComponentName.h"
#include "core/Hooks.h"
#include "core/Node.h"
#include "core/Part.h"
#include "style/StyleSheet.h"
#include <optional>
#include <string>
#include <vector>

namespace mtest
{
	using namespace mocca;
	using namespace mocca::styles;

	class StyleSheetTest : public SurfaceTest
	{
	public:
		StyleSheetTest() : SurfaceTest("mocca.test.stylesheet")
		{
		}
	};

	auto sheetLabelled(
		std::string id,
		std::string cls,
		std::vector<Element> kids = {}
	) -> Element
	{
		return mocca::box(
			mocca::BoxDescriptor{
				.Children = std::move(kids),
				.Id = std::move(id),
				.Class = std::move(cls),
			}
		);
	}

	auto colorOf(const StyleList& list) -> Color
	{
		const StyleEntry* e = list.Find(StyleProperty::BackgroundColor);
		if (e == nullptr)
		{
			return colors::Transparent;
		}
		return getStyleEntryValue<Color>(*e);
	}

	auto bgOf(const mocca::detail::Node* node) -> Color
	{
		return node->ResolveStyle().Get<StyleProperty::BackgroundColor>();
	}

	auto widthOfNode(const mocca::detail::Node* node) -> float
	{
		auto sizing = node->ResolveStyle().Get<StyleProperty::Width>();
		const auto* length = std::get_if<Length>(&sizing);
		return length == nullptr ? -1.0F : length->Value;
	}

	auto widthOf(const StyleList& list) -> float
	{
		const StyleEntry* e = list.Find(StyleProperty::Width);
		if (e == nullptr)
		{
			return -1.0F;
		}
		auto sizing = getStyleEntryValue<SizingValue>(*e);
		const auto* len = std::get_if<Length>(&sizing);
		return len == nullptr ? -1.0F : len->Value;
	}

	TEST_F(StyleSheetTest, CascadesByIdClassAndKind)
	{
		auto* s = AddSurface(
			{.Width = 200, .Height = 200, .Title = "sheet"},
			[]() -> Element
			{
				return sheetLabelled(
					"page",
					"root",
					{sheetLabelled("card", "card primary")}
				);
			}
		);

		ASSERT_NE(s, nullptr);
		Tick();

		auto* card = s->Tree()->QuerySelector(Selector{"#card"});
		ASSERT_NE(card, nullptr);

		StyleSheet sheet;
		EXPECT_TRUE(sheet.Add("box", {BackgroundColor(colors::Red)}));
		EXPECT_TRUE(sheet.Add(".card", {BackgroundColor(colors::Green)}));
		EXPECT_TRUE(sheet.Add("#card", {BackgroundColor(colors::Blue)}));
		EXPECT_TRUE(sheet.Add("box", {Width(px(10))}));

		StyleList resolved = sheet.Resolve(*card);

		EXPECT_EQ(colorOf(resolved), colors::Blue);
		EXPECT_FLOAT_EQ(widthOf(resolved), 10.0F);
	}

	TEST_F(StyleSheetTest, SourceOrderBreaksTies)
	{
		auto* s = AddSurface(
			{.Width = 200, .Height = 200, .Title = "order"},
			[]() -> Element
			{
				return sheetLabelled(
					"page",
					"root",
					{sheetLabelled("card", "card")}
				);
			}
		);

		ASSERT_NE(s, nullptr);
		Tick();

		auto* card = s->Tree()->QuerySelector(Selector{".card"});
		ASSERT_NE(card, nullptr);

		StyleSheet sheet;
		EXPECT_TRUE(sheet.Add(".card", {BackgroundColor(colors::Red)}));
		EXPECT_TRUE(sheet.Add(".card", {BackgroundColor(colors::Green)}));
		EXPECT_TRUE(sheet.Add(".card", {Width(px(20))}));

		StyleList resolved = sheet.Resolve(*card);

		EXPECT_EQ(colorOf(resolved), colors::Green);
		EXPECT_FLOAT_EQ(widthOf(resolved), 20.0F);
	}

	TEST_F(StyleSheetTest, RulesAreSortedBySpecificity)
	{
		StyleSheet sheet;
		EXPECT_TRUE(sheet.Add("#a", {Width(px(3))}));
		EXPECT_TRUE(sheet.Add("box", {Width(px(1))}));
		EXPECT_TRUE(sheet.Add(".b", {Width(px(2))}));

		ASSERT_EQ(sheet.Size(), 3U);
		EXPECT_LT(sheet.Rules()[0].Specificity, sheet.Rules()[1].Specificity);
		EXPECT_LT(sheet.Rules()[1].Specificity, sheet.Rules()[2].Specificity);
		EXPECT_EQ(sheet.Rules()[0].Selector.Text(), "box");
		EXPECT_EQ(sheet.Rules()[2].Selector.Text(), "#a");
	}

	TEST_F(StyleSheetTest, HonoursCombinators)
	{
		auto* s = AddSurface(
			{.Width = 200, .Height = 200, .Title = "comb"},
			[]() -> Element
			{
				return sheetLabelled(
					"page",
					"root",
					{
						sheetLabelled(
							"panel",
							"panel",
							{sheetLabelled("inner", "item")}
						),
						sheetLabelled("loose", "item"),
					}
				);
			}
		);

		ASSERT_NE(s, nullptr);
		Tick();

		auto* inner = s->Tree()->QuerySelector(Selector{"#inner"});
		auto* loose = s->Tree()->QuerySelector(Selector{"#loose"});
		ASSERT_NE(inner, nullptr);
		ASSERT_NE(loose, nullptr);

		StyleSheet sheet;
		EXPECT_TRUE(sheet.Add(".panel .item", {BackgroundColor(colors::Red)}));
		EXPECT_TRUE(sheet.Add(".panel > .item", {Width(px(50))}));

		StyleList inPanel = sheet.Resolve(*inner);
		EXPECT_EQ(colorOf(inPanel), colors::Red);
		EXPECT_FLOAT_EQ(widthOf(inPanel), 50.0F);

		StyleList outside = sheet.Resolve(*loose);
		EXPECT_EQ(colorOf(outside), colors::Transparent);
		EXPECT_FLOAT_EQ(widthOf(outside), -1.0F);
	}

	TEST_F(StyleSheetTest, MatchesStatesOnChange)
	{
		auto* s = AddSurface(
			{.Width = 200, .Height = 200, .Title = "states"},
			[]() -> Element
			{
				return sheetLabelled(
					"page",
					"root",
					{sheetLabelled("card", "card")}
				);
			}
		);

		ASSERT_NE(s, nullptr);
		Tick();

		auto* card = s->Tree()->QuerySelector(Selector{"#card"});
		ASSERT_NE(card, nullptr);

		StyleSheet sheet;
		EXPECT_TRUE(sheet.Add(".card", {BackgroundColor(colors::Red)}));
		EXPECT_TRUE(sheet.Add(".card:hover", {BackgroundColor(colors::Green)}));

		EXPECT_EQ(colorOf(sheet.Resolve(*card)), colors::Red);

		s->GetElementById("card").SetState(ElementState::Hovered);
		EXPECT_EQ(colorOf(sheet.Resolve(*card)), colors::Green);
	}

	TEST_F(StyleSheetTest, ResolvesPartRules)
	{
		auto* s = AddSurface(
			{.Width = 200, .Height = 200, .Title = "parts"},
			[]() -> Element
			{
				return sheetLabelled(
					"page",
					"root",
					{sheetLabelled("host", "card")}
				);
			}
		);

		ASSERT_NE(s, nullptr);
		Tick();

		auto* host = s->Tree()->QuerySelector(Selector{"#host"});
		ASSERT_NE(host, nullptr);

		StyleSheet sheet;
		EXPECT_TRUE(sheet.Add("box", {BackgroundColor(colors::Red)}));
		EXPECT_TRUE(
			sheet.Add(".card::part(label)", {BackgroundColor(colors::Blue)})
		);

		EXPECT_EQ(colorOf(sheet.Resolve(*host)), colors::Red);

		EXPECT_EQ(
			colorOf(sheet.ResolvePart(*host, mocca::part("label", {}))),
			colors::Blue
		);

		EXPECT_EQ(
			colorOf(sheet.ResolvePart(*host, mocca::part("icon", {}))),
			colors::Transparent
		);
	}

	TEST_F(StyleSheetTest, DottedComponentNames)
	{
		auto* s = AddSurface(
			{.Width = 200, .Height = 200, .Title = "nested"},
			[]() -> Element
			{
				return sheetLabelled(
					"page",
					"root",
					{mocca::component(
						mocca::ComponentFn{
							[]() -> Element
							{ return sheetLabelled("trigger", ""); }
						},
						mc_keyNone,
						"Select.Trigger"
					)}
				);
			}
		);

		ASSERT_NE(s, nullptr);
		Tick();

		auto trigger = s->QuerySelector(Selector{"Select.Trigger"});
		EXPECT_TRUE(trigger.Valid());
		EXPECT_TRUE(trigger.Matches(Selector{"Select.Trigger"}));

		EXPECT_FALSE(trigger.Matches(Selector{".Trigger"}));
		EXPECT_FALSE(trigger.Matches(Selector{"Select"}));

		StyleSheet sheet;
		EXPECT_TRUE(
			sheet.Add("Select.Trigger", {BackgroundColor(colors::Blue)})
		);
		auto* node = s->Tree()->QuerySelector(Selector{"Select.Trigger"});
		ASSERT_NE(node, nullptr);
		EXPECT_EQ(colorOf(sheet.Resolve(*node)), colors::Blue);
	}

	TEST_F(StyleSheetTest, NormalizesNestedComponentNames)
	{
		auto* s = AddSurface(
			{.Width = 10, .Height = 10, .Title = "names"},
			[]() -> Element { return sheetLabelled("page", "root"); }
		);
		ASSERT_NE(s, nullptr);

		EXPECT_EQ(
			mocca::detail::normalizeComponentName("mocca::widgets::Button_t"),
			"Button"
		);
		EXPECT_EQ(
			mocca::detail::normalizeComponentName("Sheet_t::Trigger_t"),
			"Sheet.Trigger"
		);
		EXPECT_EQ(
			mocca::detail::normalizeComponentName("mocca::Sheet_t::Content_t"),
			"Sheet.Content"
		);
		EXPECT_EQ(mocca::detail::normalizeComponentName("Card"), "Card");
	}

	TEST_F(StyleSheetTest, RejectsInvalidSelectors)
	{
		StyleSheet sheet;
		EXPECT_FALSE(sheet.Add("a >", {Width(px(1))}));
		EXPECT_FALSE(sheet.Add(".a:not(.b)", {Width(px(1))}));
		EXPECT_TRUE(sheet.Empty());
		EXPECT_TRUE(Saw("invalid selector")) << LogDump();

		EXPECT_TRUE(sheet.Add(".a", {Width(px(1))}));
		EXPECT_EQ(sheet.Size(), 1U);

		sheet.Clear();
		EXPECT_TRUE(sheet.Empty());
	}

	TEST_F(StyleSheetTest, DottedNameCountsAsType)
	{
		auto* s = AddSurface(
			{.Width = 200, .Height = 200, .Title = "speclayer"},
			[]() -> Element
			{
				mocca::Element outer{
					.Node =
						mocca::ComponentElement{
							.Fn = [](const std::any&) -> Element
							{ return sheetLabelled("inner", ""); },
							.Name = "Select.Trigger",
						},
					.Class = "big",
				};
				return sheetLabelled("page", "root", {std::move(outer)});
			}
		);

		ASSERT_NE(s, nullptr);
		Tick();

		auto* node = s->Tree()->QuerySelector(Selector{"Select.Trigger"});
		ASSERT_NE(node, nullptr);

		StyleSheet sheet;
		EXPECT_TRUE(sheet.Add(".big", {BackgroundColor(colors::Green)}));
		EXPECT_TRUE(
			sheet.Add("Select.Trigger", {BackgroundColor(colors::Blue)})
		);

		EXPECT_EQ(colorOf(sheet.Resolve(*node)), colors::Green);
	}

	TEST_F(StyleSheetTest, ApplicationAndSurfaceSheetsComposeByLayer)
	{
		auto* s = AddSurface(
			{.Width = 200, .Height = 200, .Title = "layers"},
			[]() -> Element
			{
				return sheetLabelled(
					"page",
					"root",
					{sheetLabelled("card", "card")}
				);
			}
		);

		ASSERT_NE(s, nullptr);

		StyleSheet surfaceSheet;
		EXPECT_TRUE(surfaceSheet.Add(
			"#card",
			{BackgroundColor(colors::Blue), Width(px(50))}
		));
		auto surfaceId = s->StyleSheets().Add(std::move(surfaceSheet));

		StyleSheet appSheet;
		EXPECT_TRUE(
			appSheet.Add("#card", {BackgroundColor(colors::Red), Width(px(10))})
		);
		auto appId = App().StyleSheets().Add(std::move(appSheet));

		Tick();

		auto* card = s->Tree()->QuerySelector(Selector{"#card"});
		ASSERT_NE(card, nullptr);

		EXPECT_EQ(bgOf(card), colors::Blue);
		EXPECT_FLOAT_EQ(widthOfNode(card), 50.0F);

		EXPECT_TRUE(s->StyleSheets().Remove(surfaceId));
		Tick();
		EXPECT_EQ(bgOf(card), colors::Red);
		EXPECT_FLOAT_EQ(widthOfNode(card), 10.0F);

		EXPECT_TRUE(App().StyleSheets().Remove(appId));
		Tick();
		EXPECT_EQ(bgOf(card), colors::Transparent);
	}

	TEST_F(StyleSheetTest, SheetsWinOverInlineStyle)
	{
		auto* s = AddSurface(
			{.Width = 200, .Height = 200, .Title = "inline"},
			[]() -> Element
			{
				return sheetLabelled(
					"page",
					"root",
					{
						mocca::box(
							mocca::BoxDescriptor{
								.Style =
									{
										BackgroundColor(colors::Green),
										Width(px(3)),
										Height(px(7)),
									},
								.Id = "card",
								.Class = "card",
							}
						),
					}
				);
			}
		);

		ASSERT_NE(s, nullptr);

		StyleSheet sheet;
		EXPECT_TRUE(
			sheet.Add(".card", {BackgroundColor(colors::Blue), Width(px(50))})
		);
		s->StyleSheets().Add(std::move(sheet));

		Tick();

		auto* card = s->Tree()->QuerySelector(Selector{"#card"});
		ASSERT_NE(card, nullptr);

		EXPECT_EQ(bgOf(card), colors::Blue);
		EXPECT_FLOAT_EQ(widthOfNode(card), 50.0F);

		auto height = card->ResolveStyle().Get<StyleProperty::Height>();
		const auto* length = std::get_if<Length>(&height);
		ASSERT_NE(length, nullptr);
		EXPECT_FLOAT_EQ(length->Value, 7.0F);
	}

	TEST_F(StyleSheetTest, SheetsApplyToParts)
	{
		auto* s = AddSurface(
			{.Width = 200, .Height = 200, .Title = "partsheet"},
			[]() -> Element
			{
				return sheetLabelled(
					"page",
					"root",
					{
						mocca::box(
							mocca::BoxDescriptor{
								.Style = {Width(px(100)), Height(px(100))},
								.Parts =
									{
										mocca::part(
											"label",
											{BackgroundColor(colors::Green),
											 Width(px(10)),
											 Height(px(10))}
										),
									},
								.Id = "card",
								.Class = "card",
							}
						),
					}
				);
			}
		);

		ASSERT_NE(s, nullptr);
		Tick();

		EXPECT_TRUE(rectHasColor(commandsOf(*s), colors::Green));

		StyleSheet sheet;
		EXPECT_TRUE(
			sheet.Add(".card::part(label)", {BackgroundColor(colors::Red)})
		);
		s->StyleSheets().Add(std::move(sheet));

		Tick();

		EXPECT_TRUE(rectHasColor(commandsOf(*s), colors::Red));
		EXPECT_FALSE(rectHasColor(commandsOf(*s), colors::Green));
	}

	TEST_F(StyleSheetTest, StateChangesReResolveSheets)
	{
		auto* s = AddSurface(
			{.Width = 200, .Height = 200, .Title = "statesheet"},
			[]() -> Element
			{
				return sheetLabelled(
					"page",
					"root",
					{sheetLabelled("card", "card")}
				);
			}
		);

		ASSERT_NE(s, nullptr);

		StyleSheet sheet;
		EXPECT_TRUE(sheet.Add(".card", {BackgroundColor(colors::Red)}));
		EXPECT_TRUE(sheet.Add(".card:busy", {BackgroundColor(colors::Yellow)}));
		s->StyleSheets().Add(std::move(sheet));

		Tick();

		auto* card = s->Tree()->QuerySelector(Selector{"#card"});
		ASSERT_NE(card, nullptr);
		EXPECT_EQ(bgOf(card), colors::Red);

		s->GetElementById("card").SetState("busy");
		Tick();
		EXPECT_EQ(bgOf(card), colors::Yellow);

		s->GetElementById("card").SetState("busy", false);
		Tick();
		EXPECT_EQ(bgOf(card), colors::Red);
	}

	TEST_F(StyleSheetTest, ManagerKeepsPriorityOrder)
	{
		auto* s = AddSurface(
			{.Width = 100, .Height = 100, .Title = "manager"},
			[]() -> Element
			{
				return sheetLabelled(
					"page",
					"root",
					{sheetLabelled("card", "card")}
				);
			}
		);
		ASSERT_NE(s, nullptr);
		Tick();

		auto* card = s->Tree()->QuerySelector(Selector{"#card"});
		ASSERT_NE(card, nullptr);

		StyleSheetList manager;
		auto version = manager.Version();

		StyleSheet low;
		EXPECT_TRUE(low.Add(".card", {BackgroundColor(colors::Red)}));
		manager.Add(std::move(low));

		StyleSheet high;
		EXPECT_TRUE(high.Add(".card", {BackgroundColor(colors::Blue)}));
		auto highId = manager.Add(std::move(high));

		EXPECT_EQ(manager.Size(), 2U);
		EXPECT_GT(manager.Version(), version);
		EXPECT_EQ(colorOf(manager.Resolve(*card)), colors::Blue);

		StyleSheet replacement;
		EXPECT_TRUE(replacement.Add(".card", {BackgroundColor(colors::Green)}));
		EXPECT_EQ(manager.Add(highId, std::move(replacement)), highId);
		EXPECT_EQ(manager.Size(), 2U);
		EXPECT_EQ(colorOf(manager.Resolve(*card)), colors::Green);

		EXPECT_TRUE(manager.Remove(highId));
		EXPECT_FALSE(manager.Remove(highId));
		EXPECT_EQ(colorOf(manager.Resolve(*card)), colors::Red);
	}

	TEST_F(StyleSheetTest, StructuralSelectorsStillWork)
	{
		auto* s = AddSurface(
			{.Width = 200, .Height = 200, .Title = "structural"},
			[]() -> Element
			{
				return sheetLabelled(
					"page",
					"root",
					{sheetLabelled("a", "item"), sheetLabelled("b", "item")}
				);
			}
		);

		ASSERT_NE(s, nullptr);

		StyleSheet sheet;
		EXPECT_FALSE(sheet.Structural());
		EXPECT_TRUE(
			sheet.Add(".item:first-child", {BackgroundColor(colors::Red)})
		);
		EXPECT_TRUE(sheet.Structural());
		s->StyleSheets().Add(std::move(sheet));

		Tick();

		auto* first = s->Tree()->QuerySelector(Selector{"#a"});
		auto* second = s->Tree()->QuerySelector(Selector{"#b"});
		ASSERT_NE(first, nullptr);
		ASSERT_NE(second, nullptr);

		EXPECT_EQ(bgOf(first), colors::Red);
		EXPECT_EQ(bgOf(second), colors::Transparent);
	}

	TEST_F(StyleSheetTest, MountedNodesPickUpSheets)
	{
		static std::optional<mocca::StateSetter<bool>> setFlag;
		setFlag.reset();

		auto* s = AddSurface(
			{.Width = 200, .Height = 200, .Title = "mount"},
			[]() -> Element
			{
				auto [flag, set] = mocca::useState(false);
				if (!setFlag)
				{
					setFlag.emplace(set);
				}

				std::vector<Element> kids;
				if (flag)
				{
					kids.push_back(sheetLabelled("late", "late"));
				}

				return sheetLabelled("page", "root", std::move(kids));
			}
		);

		ASSERT_NE(s, nullptr);

		StyleSheet sheet;
		EXPECT_TRUE(sheet.Add(".late", {BackgroundColor(colors::Green)}));
		s->StyleSheets().Add(std::move(sheet));

		Tick();
		EXPECT_FALSE(s->GetElementById("late").Valid());

		(*setFlag)(true);
		Tick();

		auto* late = s->Tree()->QuerySelector(Selector{"#late"});
		ASSERT_NE(late, nullptr);
		EXPECT_EQ(bgOf(late), colors::Green);
	}
}
