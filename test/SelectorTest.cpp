#include "TestSupport.h"
#include "core/Node.h"
#include "core/NodeRef.h"
#include "core/Selector.h"
#include "widgets/Button.h"
#include <string>
#include <vector>

namespace mtest
{
	using SelectorTest = SurfaceTest;

	using namespace mocca::styles;

	auto labelled(
		std::string id,
		std::string cls,
		std::vector<mocca::Element> kids = {},
		float width = 0.0F,
		float height = 0.0F,
		mocca::FocusMode focus = mocca::FocusMode::None
	) -> mocca::Element
	{
		mocca::styles::StyleList style;
		if (width > 0.0F)
		{
			style.Add(Width(px(width)));
		}
		if (height > 0.0F)
		{
			style.Add(Height(px(height)));
		}

		return mocca::box({
			.Style = style,
			.Children = std::move(kids),
			.Focus = focus,
			.Id = std::move(id),
			.Class = std::move(cls),
		});
	}

	TEST_F(SelectorTest, ParsesSimpleSelectors)
	{
		mocca::Selector id{"#panel"};
		EXPECT_TRUE(id.Valid());
		EXPECT_EQ(id.Id(), "panel");
		EXPECT_TRUE(id.Classes().empty());
		EXPECT_TRUE(id.Kind().empty());

		mocca::Selector cls{".card"};
		EXPECT_TRUE(cls.Valid());
		ASSERT_EQ(cls.Classes().size(), 1U);
		EXPECT_EQ(cls.Classes()[0], "card");

		mocca::Selector compound{"#panel.card.primary"};
		EXPECT_TRUE(compound.Valid());
		EXPECT_EQ(compound.Id(), "panel");
		EXPECT_EQ(compound.Classes().size(), 2U);

		mocca::Selector kind{"text"};
		EXPECT_TRUE(kind.Valid());
		EXPECT_EQ(kind.Kind(), "text");

		mocca::Selector all{"*"};
		EXPECT_TRUE(all.Valid());
		EXPECT_EQ(all.Kind(), "*");

		EXPECT_FALSE(mocca::Selector{}.Valid());
	}

	TEST_F(SelectorTest, RejectsUnsupportedSyntax)
	{
		for (const char* text : {
				 "a >",
				 "> a",
				 ".a , .b",
				 ".a:not(.b)",
				 "[data-x]",
				 "#",
				 ".",
				 ":nth-child(x)",
				 ":nth-child(0)",
				 "#a#b",
				 ".a::part()",
				 ".a::part(b) .c",
			 })
		{
			mocca::Selector selector{text};
			EXPECT_FALSE(selector.Valid()) << text;
		}

		EXPECT_TRUE(Saw("invalid selector")) << LogDump();

		EXPECT_TRUE(mocca::Selector(".a::before").Valid());
		EXPECT_FALSE(mocca::Selector(".a::before .b").Valid());
		EXPECT_FALSE(mocca::Selector(".a::name(x)").Valid());
	}

	TEST_F(SelectorTest, MatchesIdClassAndKind)
	{
		auto* s = AddSurface(
			{
				.Width = 200,
				.Height = 200,
				.Title = "matching",
			},
			[]() -> mocca::Element
			{
				return labelled(
					"page",
					"root",
					{
						labelled("card", "card  primary"),
						mocca::text(
							mocca::TextDescriptor{
								.Content = "hello",
								.Id = "caption",
								.Class = "muted",
							}
						),
					}
				);
			}
		);

		ASSERT_NE(s, nullptr);
		Tick();

		auto card = s->GetElementById("card");
		ASSERT_TRUE(card.Valid());
		EXPECT_TRUE(card.Matches(mocca::Selector{"#card"}));
		EXPECT_FALSE(card.Matches(mocca::Selector{"#other"}));
		EXPECT_TRUE(card.Matches(mocca::Selector{".card"}));
		EXPECT_TRUE(card.Matches(mocca::Selector{".primary"}));
		EXPECT_FALSE(card.Matches(mocca::Selector{".secondary"}));
		EXPECT_TRUE(card.Matches(mocca::Selector{".card.primary"}));
		EXPECT_FALSE(card.Matches(mocca::Selector{".card.missing"}));
		EXPECT_TRUE(card.Matches(mocca::Selector{"#card.card"}));
		EXPECT_TRUE(card.Matches(mocca::Selector{"*"}));
		EXPECT_TRUE(card.Matches(mocca::Selector{"box"}));
		EXPECT_FALSE(card.Matches(mocca::Selector{"text"}));

		auto caption = s->GetElementById("caption");
		ASSERT_TRUE(caption.Valid());
		EXPECT_TRUE(caption.Matches(mocca::Selector{"text"}));
		EXPECT_TRUE(caption.Matches(mocca::Selector{".muted"}));
		EXPECT_FALSE(caption.Matches(mocca::Selector{"box"}));

		EXPECT_TRUE(card.HasClass("primary"));
		EXPECT_FALSE(card.HasClass("primar"));
	}

	TEST_F(SelectorTest, QueriesTheTreeInPreOrder)
	{
		auto* s = AddSurface(
			{
				.Width = 300,
				.Height = 300,
				.Title = "tree",
			},
			[]() -> mocca::Element
			{
				return labelled(
					"page",
					"root",
					{
						labelled(
							"left",
							"panel",
							{labelled("left-item", "item")}
						),
						labelled(
							"right",
							"panel",
							{labelled("right-item", "item")}
						),
					}
				);
			}
		);

		ASSERT_NE(s, nullptr);
		Tick();

		auto items = s->QuerySelectorAll(mocca::Selector{".item"});
		ASSERT_EQ(items.size(), 2U);
		EXPECT_EQ(items[0].ElementId(), "left-item");
		EXPECT_EQ(items[1].ElementId(), "right-item");

		EXPECT_EQ(
			s->QuerySelector(mocca::Selector{".panel"}).ElementId(),
			"left"
		);

		EXPECT_EQ(
			s->QuerySelector(mocca::Selector{"#page"}).ElementId(),
			"page"
		);

		EXPECT_FALSE(s->QuerySelector(mocca::Selector{".nothing"}).Valid());
		EXPECT_EQ(s->QuerySelectorAll(mocca::Selector{".nothing"}).size(), 0U);
		EXPECT_FALSE(s->GetElementById("nothing").Valid());
		EXPECT_FALSE(s->GetElementById("").Valid());
	}

	TEST_F(SelectorTest, ClosestWalksUp)
	{
		auto* s = AddSurface(
			{
				.Width = 300,
				.Height = 300,
				.Title = "closest",
			},
			[]() -> mocca::Element
			{
				return labelled(
					"page",
					"root",
					{
						labelled(
							"outer",
							"card",
							{labelled("inner", "chip label")}
						),
					}
				);
			}
		);

		ASSERT_NE(s, nullptr);
		Tick();

		auto inner = s->GetElementById("inner");
		ASSERT_TRUE(inner.Valid());

		EXPECT_EQ(inner.Closest(mocca::Selector{".card"}).ElementId(), "outer");
		EXPECT_EQ(
			inner.Closest(mocca::Selector{".label"}).ElementId(),
			"inner"
		);
		EXPECT_FALSE(inner.Closest(mocca::Selector{".nope"}).Valid());
	}

	TEST_F(SelectorTest, NodeRefQueriesSubtree)
	{
		auto* s = AddSurface(
			{
				.Width = 300,
				.Height = 300,
				.Title = "subtree",
			},
			[]() -> mocca::Element
			{
				return labelled(
					"page",
					"root",
					{
						labelled(
							"left",
							"panel",
							{labelled("left-item", "item")}
						),
						labelled(
							"right",
							"panel",
							{labelled("right-item", "item")}
						),
					}
				);
			}
		);

		ASSERT_NE(s, nullptr);
		Tick();

		auto left = s->GetElementById("left");
		ASSERT_TRUE(left.Valid());

		auto items = left.QuerySelectorAll(mocca::Selector{".item"});
		ASSERT_EQ(items.size(), 1U);
		EXPECT_EQ(items[0].ElementId(), "left-item");

		EXPECT_FALSE(left.QuerySelector(mocca::Selector{".panel"}).Valid());

		auto page = left.Closest(mocca::Selector{"#page"});
		ASSERT_TRUE(page.Valid());
		EXPECT_EQ(page.QuerySelectorAll(mocca::Selector{".item"}).size(), 2U);
	}

	TEST_F(SelectorTest, ParsesCombinatorsStatesAndParts)
	{
		mocca::Selector complex{"#page .card > .title:first-child"};
		EXPECT_TRUE(complex.Valid());
		EXPECT_TRUE(complex.Complex());
		EXPECT_EQ(complex.Classes().size(), 1U);
		EXPECT_EQ(complex.Classes()[0], "title");

		mocca::Selector part{".card::part(badge)"};
		EXPECT_TRUE(part.Valid());
		EXPECT_EQ(part.Part(), "badge");

		mocca::Selector states{".item:hover:busy"};
		EXPECT_TRUE(states.Valid());
		ASSERT_EQ(states.States().size(), 1U);
		EXPECT_EQ(states.States()[0], "busy");

		EXPECT_FALSE(mocca::Selector{"a >"}.Valid());
		EXPECT_FALSE(mocca::Selector{"> a"}.Valid());
		EXPECT_FALSE(mocca::Selector{"a, b"}.Valid());
		EXPECT_FALSE(mocca::Selector{".a:not(.b)"}.Valid());
		EXPECT_FALSE(mocca::Selector{".a::part(b) .c"}.Valid());
		EXPECT_FALSE(mocca::Selector{":nth-child(0)"}.Valid());
	}

	TEST_F(SelectorTest, DescendantAndChildCombinators)
	{
		auto* s = AddSurface(
			{
				.Width = 300,
				.Height = 300,
				.Title = "combinators",
			},
			[]() -> mocca::Element
			{
				return labelled(
					"page",
					"root",
					{
						labelled(
							"body",
							"panel",
							{
								labelled("item", "chip"),
							}
						),
					}
				);
			}
		);

		ASSERT_NE(s, nullptr);
		Tick();

		EXPECT_TRUE(s->QuerySelector(mocca::Selector{"#page .chip"}).Valid());
		EXPECT_TRUE(s->QuerySelector(mocca::Selector{"#body .chip"}).Valid());
		EXPECT_TRUE(
			s->QuerySelector(mocca::Selector{".panel > .chip"}).Valid()
		);

		EXPECT_FALSE(
			s->QuerySelector(mocca::Selector{"#page > .chip"}).Valid()
		);

		EXPECT_TRUE(s->QuerySelector(mocca::Selector{"#page > #body"}).Valid());
		EXPECT_FALSE(s->QuerySelector(mocca::Selector{"#item > *"}).Valid());
	}

	TEST_F(SelectorTest, SiblingCombinators)
	{
		auto* s = AddSurface(
			{
				.Width = 300,
				.Height = 300,
				.Title = "siblings",
			},
			[]() -> mocca::Element
			{
				return labelled(
					"page",
					"root",
					{
						labelled("first", "row"),
						labelled("second", "row"),
						labelled("third", "row"),
					}
				);
			}
		);

		ASSERT_NE(s, nullptr);
		Tick();

		EXPECT_EQ(
			s->QuerySelector(mocca::Selector{"#first + .row"}).ElementId(),
			"second"
		);
		EXPECT_FALSE(
			s->QuerySelector(mocca::Selector{"#first + #third"}).Valid()
		);
		EXPECT_EQ(
			s->QuerySelector(mocca::Selector{"#first ~ #third"}).ElementId(),
			"third"
		);
		EXPECT_FALSE(
			s->QuerySelector(mocca::Selector{"#third ~ #first"}).Valid()
		);
	}

	TEST_F(SelectorTest, StructuralPseudoClasses)
	{
		auto* s = AddSurface(
			{
				.Width = 300,
				.Height = 300,
				.Title = "structure",
			},
			[]() -> mocca::Element
			{
				return labelled(
					"page",
					"root",
					{
						labelled("first", "row"),
						labelled("second", "row"),
						labelled("third", "row"),
						labelled("lonely", "row", {labelled("only", "leaf")}),
					}
				);
			}
		);

		ASSERT_NE(s, nullptr);
		Tick();

		EXPECT_EQ(
			s->QuerySelector(mocca::Selector{".row:first-child"}).ElementId(),
			"first"
		);
		EXPECT_EQ(
			s->QuerySelector(mocca::Selector{".row:last-child"}).ElementId(),
			"lonely"
		);
		EXPECT_EQ(
			s->QuerySelector(mocca::Selector{".row:nth-child(2)"}).ElementId(),
			"second"
		);
		EXPECT_EQ(
			s->QuerySelector(mocca::Selector{".leaf:only-child"}).ElementId(),
			"only"
		);
		EXPECT_TRUE(s->QuerySelector(mocca::Selector{"#page:root"}).Valid());
		EXPECT_FALSE(s->QuerySelector(mocca::Selector{"#first:root"}).Valid());
		EXPECT_TRUE(s->QuerySelector(mocca::Selector{"#only:empty"}).Valid());
		EXPECT_FALSE(s->QuerySelector(mocca::Selector{"#page:empty"}).Valid());
	}

	TEST_F(SelectorTest, HoverFocusStates)
	{
		auto* s = AddSurface(
			{
				.Width = 200,
				.Height = 200,
				.Title = "states",
			},
			[]() -> mocca::Element
			{
				return labelled(
					"page",
					"root",
					{
						labelled(
							"target",
							"hit",
							{labelled("inner", "dot", {}, 40.0F, 40.0F)},
							100.0F,
							100.0F,
							mocca::FocusMode::Program
						),
						labelled(
							"other",
							"hit",
							{},
							100.0F,
							100.0F,
							mocca::FocusMode::Program
						),
					},
					200.0F,
					200.0F
				);
			}
		);

		ASSERT_NE(s, nullptr);
		Tick();

		EXPECT_FALSE(s->QuerySelector(mocca::Selector{".hit:hover"}).Valid());

		auto center = [&](const char* id) -> mocca::Vector2
		{
			auto rect = s->GetElementById(id).Rect();
			return {
				.X = rect.X + (rect.Width / 2.0F),
				.Y = rect.Y + (rect.Height / 2.0F),
			};
		};

		auto targetPoint = center("target");
		InputSequence{}.Move(targetPoint.X, targetPoint.Y).Flush(*s);

		auto hovered = s->QuerySelector(mocca::Selector{":hover"});
		ASSERT_TRUE(hovered.Valid());
		EXPECT_EQ(
			s->QuerySelector(mocca::Selector{".hit:hover"}).ElementId(),
			"target"
		);

		EXPECT_TRUE(s->GetElementById("page").HasState("hover"));

		auto otherPoint = center("other");
		InputSequence{}.Move(otherPoint.X, otherPoint.Y).Flush(*s);
		EXPECT_EQ(
			s->QuerySelector(mocca::Selector{".hit:hover"}).ElementId(),
			"other"
		);
		EXPECT_FALSE(s->GetElementById("target").HasState("hover"));

		s->SetInputSource(mocca::InputSource::Keyboard);
		s->GetElementById("other").Focus();
		Tick();

		auto focused = s->GetElementById("other");
		EXPECT_TRUE(focused.HasState("focus"));
		EXPECT_TRUE(focused.HasState("focus-visible"));
		EXPECT_TRUE(s->GetElementById("page").HasState("focus-within"));
		EXPECT_FALSE(s->GetElementById("target").HasState("focus"));

		EXPECT_EQ(
			s->QuerySelector(mocca::Selector{".hit:focus"}).ElementId(),
			"other"
		);
		EXPECT_TRUE(
			s->QuerySelector(mocca::Selector{"#page:focus-within > .hit"})
				.Valid()
		);
	}

	TEST_F(SelectorTest, UserStates)
	{
		auto* s = AddSurface(
			{
				.Width = 200,
				.Height = 200,
				.Title = "user-states",
			},
			[]() -> mocca::Element
			{ return labelled("job", "card", {labelled("bar", "track")}); }
		);

		ASSERT_NE(s, nullptr);
		Tick();

		auto job = s->GetElementById("job");
		ASSERT_TRUE(job.Valid());
		EXPECT_FALSE(job.HasState("busy"));
		EXPECT_FALSE(s->QuerySelector(mocca::Selector{":busy"}).Valid());

		job.SetState("busy");
		EXPECT_TRUE(job.HasState("busy"));
		EXPECT_EQ(
			s->QuerySelector(mocca::Selector{".card:busy"}).ElementId(),
			"job"
		);

		job.SetState("busy", false);
		EXPECT_FALSE(job.HasState("busy"));
		EXPECT_FALSE(s->QuerySelector(mocca::Selector{":busy"}).Valid());

		job.SetState("disabled");
		EXPECT_TRUE(job.HasState("disabled"));
		EXPECT_TRUE(s->QuerySelector(mocca::Selector{":disabled"}).Valid());
	}

	TEST_F(SelectorTest, ComponentNames)
	{
		auto card = []() -> mocca::Element
		{ return labelled("card", "surface"); };

		auto* s = AddSurface(
			{
				.Width = 200,
				.Height = 200,
				.Title = "components",
			},
			[card]() -> mocca::Element
			{
				return labelled(
					"page",
					"root",
					{
						mocca::component(card, mc_keyNone, "Card"),
						mocca::box({.Id = "plain"}),
					}
				);
			}
		);

		ASSERT_NE(s, nullptr);
		Tick();

		auto component = s->QuerySelector(mocca::Selector{"Card"});
		ASSERT_TRUE(component.Valid()) << "a component is matched by its name";
		EXPECT_EQ(component.Classes(), "");

		auto inner = s->QuerySelector(mocca::Selector{"#card"});
		ASSERT_TRUE(inner.Valid());
		EXPECT_EQ(inner.Closest(mocca::Selector{"Card"}).Id(), component.Id());

		EXPECT_TRUE(s->QuerySelector(mocca::Selector{"component"}).Valid());
		EXPECT_FALSE(s->QuerySelector(mocca::Selector{"Missing"}).Valid());
		EXPECT_NE(component.Id(), inner.Id());
	}

	TEST_F(SelectorTest, PartSelectors)
	{
		auto* s = AddSurface(
			{
				.Width = 200,
				.Height = 200,
				.Title = "parts",
			},
			[]() -> mocca::Element
			{
				return labelled(
					"page",
					"root",
					{
						labelled(
							"card",
							"card",
							{
								mocca::text({
									.Content = "hi",
									.Parts = {
										mocca::part(
											mocca::ElementKey("badge"),
											{}
										),
									},
								}),
							}
						),
					}
				);
			}
		);

		ASSERT_NE(s, nullptr);
		Tick();

		auto* card = mocca::detail::Node::FindById(s->Tree(), "card");
		ASSERT_NE(card, nullptr);
		ASSERT_NE(card->Children[0]->Parts, nullptr);

		const mocca::Part& badge = (*card->Children[0]->Parts)[0];
		EXPECT_EQ(
			card->Children[0]->FindPart(mocca::ElementKey("badge")),
			&badge
		);

		mocca::Selector match{".card ::part(badge)"};
		EXPECT_TRUE(match.Valid());
		EXPECT_TRUE(card->Children[0]->MatchesPart(badge, match));
		EXPECT_FALSE(card->MatchesPart(badge, match));

		EXPECT_FALSE(card->Children[0]->MatchesPart(
			badge,
			mocca::Selector{".other ::part(badge)"}
		));
		EXPECT_FALSE(card->Children[0]->MatchesPart(
			badge,
			mocca::Selector{".card ::part(nope)"}
		));

		EXPECT_FALSE(
			card->Children[0]->Matches(mocca::Selector{".card ::part(badge)"})
		);
	}

	TEST_F(SelectorTest, WidgetsExposeStates)
	{
		auto* s = AddSurface(
			{
				.Width = 200,
				.Height = 200,
				.Title = "widget-states",
			},
			[]() -> mocca::Element
			{
				return mocca::box({
					.Children =
						{
							mocca::widgets::Button({
								.Disabled = true,
								.Children = {mocca::text("nope")},
							}),
						},
					.Id = "page",
				});
			}
		);

		ASSERT_NE(s, nullptr);
		Tick();
		s->MarkRootComponentDirty();
		Tick();

		EXPECT_TRUE(s->QuerySelector(mocca::Selector{"Button"}).Valid());
		EXPECT_TRUE(s->QuerySelector(mocca::Selector{":disabled"}).Valid());
	}

	TEST_F(SelectorTest, SurfaceIds)
	{
		auto* parent = AddSurface(
			{
				.Width = 200,
				.Height = 200,
				.Title = "parent",
				.Id = "main",
			},
			[]() -> mocca::Element
			{
				return labelled(
					"page",
					"root",
					{
						labelled("row", "row"),
					},
					200.0F,
					200.0F
				);
			}
		);

		ASSERT_NE(parent, nullptr);

		auto* child = AddChildSurface(
			parent,
			{
				.Width = 100,
				.Height = 100,
				.Title = "child",
				.Id = "popover",
			},
			[]() -> mocca::Element
			{
				return labelled(
					"pop",
					"root",
					{
						labelled("tip", "tip"),
					},
					100.0F,
					100.0F
				);
			}
		);

		ASSERT_NE(child, nullptr);
		Tick();

		EXPECT_EQ(parent->GetId(), "main");
		EXPECT_EQ(child->GetId(), "popover");

		auto root = parent->QuerySelector({"##main"});
		ASSERT_TRUE(root.Valid());
		EXPECT_EQ(root.ElementId(), "page");
		EXPECT_EQ(child->QuerySelector({"##popover"}).ElementId(), "pop");

		EXPECT_EQ(parent->QuerySelector({"##main .row"}).ElementId(), "row");
		EXPECT_TRUE(root.Matches({"##main:root"}))
			<< ":root and ##id agree on the root";

		EXPECT_FALSE(parent->QuerySelector({"##popover"}).Valid());
		EXPECT_FALSE(parent->QuerySelector({"##popover .tip"}).Valid());
		EXPECT_FALSE(child->QuerySelector({"##main"}).Valid());
		EXPECT_FALSE(child->QuerySelector({"##main .row"}).Valid());

		EXPECT_FALSE(parent->QuerySelector({"##nope"}).Valid());
		EXPECT_FALSE(parent->GetElementById("row").Matches({"##popover"}));
	}

	TEST_F(SelectorTest, ClassChangesOnRerender)
	{
		bool on = false;
		auto* s = AddSurface(
			{
				.Width = 100,
				.Height = 100,
				.Title = "classes",
			},
			[&on]() -> mocca::Element
			{
				return labelled(
					"target",
					mocca::classes("base", on ? "is-on" : "")
				);
			}
		);

		ASSERT_NE(s, nullptr);
		Tick();

		auto target = s->GetElementById("target");
		ASSERT_TRUE(target.Valid());
		EXPECT_EQ(target.Classes(), "base");
		EXPECT_TRUE(target.HasClass("base"));
		EXPECT_EQ(s->QuerySelectorAll(mocca::Selector{".is-on"}).size(), 0U);

		on = true;
		s->MarkRootComponentDirty();
		Tick();

		EXPECT_EQ(target.Classes(), "base is-on");
		EXPECT_TRUE(target.HasClass("is-on"));

		auto flagged = s->QuerySelector(mocca::Selector{".is-on"});
		ASSERT_TRUE(flagged.Valid());
		EXPECT_EQ(flagged.ElementId(), "target");
		EXPECT_EQ(flagged.Id(), target.Id());
	}
}
