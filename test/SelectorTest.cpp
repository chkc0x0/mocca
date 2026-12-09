#include "TestSupport.h"
#include "core/Node.h"
#include "core/NodeRef.h"
#include "core/Selector.h"
#include <string>
#include <vector>

namespace mtest
{
	using SelectorTest = SurfaceTest;

	auto labelled(
		std::string id,
		std::string cls,
		std::vector<mocca::Element> kids = {}
	) -> mocca::Element
	{
		return mocca::box(
			mocca::BoxDescriptor{
				.Children = std::move(kids),
				.Id = std::move(id),
				.Class = std::move(cls),
			}
		);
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
		for (const char* text :
			 {"#a .b", ".a > .b", ":hover", "[data-x]", "#", "."})
		{
			mocca::Selector selector{text};
			EXPECT_FALSE(selector.Valid()) << text;
		}

		EXPECT_TRUE(Saw("invalid selector")) << LogDump();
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
		EXPECT_EQ(inner.Closest(mocca::Selector{".label"}).ElementId(), "inner");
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
