#include "TestSupport.h"
#include "a11y/Snapshot.h"
#include "core/NodeRef.h"
#include "widgets/Accordion.h"
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace mtest
{
	using mocca::widgets::Accordion;
	using mocca::widgets::AccordionController;
	using mocca::widgets::AccordionProps;

	using AccordionTest = SurfaceTest;

	struct AccordionRefs
	{
		mocca::NodeRef First;
		mocca::NodeRef Second;
		mocca::NodeRef Third;
	};

	auto item(
		const std::string& value,
		const std::string& label,
		mocca::NodeRef* trigger,
		bool disabled = false,
		std::function<void(bool, mocca::behaviors::ChangeDetails&)>
			onOpenChange = nullptr
	) -> mocca::Element
	{
		return Accordion.Item({
			.Value = value,
			.Disabled = disabled,
			.OnOpenChange = std::move(onOpenChange),
			.Children = {
				Accordion.Header({
					.Children =
						{
							Accordion.Trigger({
								.Ref = trigger,
								.Children = {mocca::text(label)},
							}),
						},
				}),
				Accordion.Panel({
					.Children = {mocca::text(label + " body")},
				}),
			},
		});
	}

	auto accordionOf(AccordionRefs& refs, AccordionProps props)
		-> mocca::Element
	{
		props.Children = {
			item("a", "Alpha", &refs.First),
			item("b", "Bravo", &refs.Second),
			item("c", "Charlie", &refs.Third),
		};

		return Accordion(props);
	}

	auto addAccordion(
		AccordionTest& test,
		AccordionRefs& refs,
		AccordionProps props = {}
	) -> mocca::Surface*
	{
		return test.AddSurface(
			{
				.Width = 300,
				.Height = 400,
				.Title = "accordion",
			},
			[&refs, props = std::move(props)]() -> mocca::Element
			{ return accordionOf(refs, props); }
		);
	}

	auto clickTrigger(mocca::Surface* surface, mocca::NodeRef& trigger) -> void
	{
		mocca::Rectangle rect = trigger.Rect();
		mtest::click(
			*surface,
			rect.X + (rect.Width * 0.5F),
			rect.Y + (rect.Height * 0.5F)
		);
	}

	auto snapshotOf(mocca::Surface* surface)
		-> std::shared_ptr<const mocca::aria::Snapshot>
	{
		return surface->BuildA11ySnapshot();
	}

	auto expandedCount(const mocca::aria::Snapshot& snapshot) -> int
	{
		int count = 0;
		for (const auto& node : snapshot.Nodes)
		{
			if (node.Props != nullptr && node.Props->Expanded.value_or(false))
			{
				count++;
			}
		}

		return count;
	}

	auto findById(
		const mocca::aria::Snapshot& snapshot,
		mocca::detail::NodeId id
	) -> const mocca::aria::Node*
	{
		for (const auto& node : snapshot.Nodes)
		{
			if (node.Id == id)
			{
				return &node;
			}
		}

		return nullptr;
	}

	TEST_F(AccordionTest, StartsClosedWithoutDefault)
	{
		AccordionRefs refs;
		auto controller = Accordion.Controller();

		AccordionProps props{};
		props.Controller = controller;

		auto* s = addAccordion(*this, refs, std::move(props));
		Tick();
		Tick();

		ASSERT_TRUE(refs.First.Valid());
		EXPECT_GT(refs.First.Rect().Height, 0.0F);
		EXPECT_TRUE(controller.GetValue().empty());

		EXPECT_FLOAT_EQ(
			refs.Second.Rect().Y,
			refs.First.Rect().Y + refs.First.Rect().Height
		);

		EXPECT_EQ(expandedCount(*snapshotOf(s)), 0);
	}

	TEST_F(AccordionTest, PressOpensAndClosesPanel)
	{
		AccordionRefs refs;
		auto controller = Accordion.Controller();

		AccordionProps props{};
		props.Controller = controller;

		auto* s = addAccordion(*this, refs, std::move(props));
		Tick();
		Tick();

		float closedY = refs.Second.Rect().Y;

		clickTrigger(s, refs.First);
		Tick(2);

		EXPECT_TRUE(controller.IsOpen("a"));
		EXPECT_GT(refs.Second.Rect().Y, closedY);

		clickTrigger(s, refs.First);
		Tick(2);

		EXPECT_FALSE(controller.IsOpen("a"));
		EXPECT_FLOAT_EQ(refs.Second.Rect().Y, closedY);
	}

	TEST_F(AccordionTest, SingleModeReplacesOpen)
	{
		AccordionRefs refs;
		auto controller = Accordion.Controller();

		AccordionProps props{};
		props.Controller = controller;

		auto* s = addAccordion(*this, refs, std::move(props));
		Tick();
		Tick();

		clickTrigger(s, refs.First);
		Tick(2);
		EXPECT_TRUE(controller.IsOpen("a"));

		clickTrigger(s, refs.Second);
		Tick(2);

		EXPECT_FALSE(controller.IsOpen("a"));
		EXPECT_TRUE(controller.IsOpen("b"));
		EXPECT_EQ(expandedCount(*snapshotOf(s)), 1);
	}

	TEST_F(AccordionTest, MultipleKeepsBothOpen)
	{
		AccordionRefs refs;
		auto controller = Accordion.Controller();

		AccordionProps props{};
		props.Multiple = true;
		props.Controller = controller;

		auto* s = addAccordion(*this, refs, std::move(props));
		Tick();
		Tick();

		clickTrigger(s, refs.First);
		Tick(2);
		float oneOpen = refs.Third.Rect().Y;

		clickTrigger(s, refs.Second);
		Tick(2);

		EXPECT_TRUE(controller.IsOpen("a"));
		EXPECT_TRUE(controller.IsOpen("b"));
		EXPECT_GT(refs.Third.Rect().Y, oneOpen);
	}

	TEST_F(AccordionTest, CollapsibleFalseKeepsOneOpen)
	{
		AccordionRefs refs;
		auto controller = Accordion.Controller();

		AccordionProps props{};
		props.Collapsible = false;
		props.DefaultValue = {"a"};
		props.Controller = controller;

		auto* s = addAccordion(*this, refs, std::move(props));
		Tick();
		Tick();

		ASSERT_TRUE(controller.IsOpen("a"));

		clickTrigger(s, refs.First);
		Tick(2);

		EXPECT_TRUE(controller.IsOpen("a"));
		EXPECT_EQ(expandedCount(*snapshotOf(s)), 1);

		auto snapshot = snapshotOf(s);
		const mocca::aria::Node* trigger = nullptr;
		for (const auto& node : snapshot->Nodes)
		{
			if (node.Role == mocca::aria::Role::Button)
			{
				trigger = &node;
				break;
			}
		}

		ASSERT_NE(trigger, nullptr);
		ASSERT_TRUE(trigger->Props != nullptr);
		EXPECT_TRUE(trigger->Props->Disabled);
	}

	TEST_F(AccordionTest, DisabledItemInert)
	{
		AccordionRefs refs;
		auto controller = Accordion.Controller();

		AccordionProps props{};
		props.Controller = controller;

		auto* s = AddSurface(
			{.Width = 300, .Height = 400, .Title = "accordion-disabled"},
			[&refs, props]() -> mocca::Element
			{
				AccordionProps local = props;
				local.Children = {
					item("a", "Alpha", &refs.First, true),
					item("b", "Bravo", &refs.Second),
				};

				return Accordion(local);
			}
		);

		Tick();
		Tick();

		clickTrigger(s, refs.First);
		Tick(2);

		EXPECT_FALSE(controller.IsOpen("a"));
		EXPECT_TRUE(controller.GetValue().empty());
	}

	TEST_F(AccordionTest, TriggerControlsPanel)
	{
		AccordionRefs refs;
		auto* s = addAccordion(*this, refs);
		Tick();
		Tick();

		clickTrigger(s, refs.First);
		Tick(2);

		auto snapshot = snapshotOf(s);
		ASSERT_NE(snapshot, nullptr);

		const mocca::aria::Node* trigger = nullptr;
		for (const auto& node : snapshot->Nodes)
		{
			if (node.Props != nullptr && node.Props->Expanded.value_or(false))
			{
				trigger = &node;
				break;
			}
		}

		ASSERT_NE(trigger, nullptr);
		ASSERT_EQ(trigger->Controls.size(), 1U);

		const auto* panelNode = findById(*snapshot, trigger->Controls.front());
		ASSERT_NE(panelNode, nullptr);
		EXPECT_EQ(panelNode->Role, mocca::aria::Role::Region);
		ASSERT_EQ(panelNode->LabelledBy.size(), 1U);
	}

	TEST_F(AccordionTest, HeaderIsThirdLevelHeading)
	{
		AccordionRefs refs;
		auto* s = addAccordion(*this, refs);
		Tick();

		auto snapshot = snapshotOf(s);
		ASSERT_NE(snapshot, nullptr);

		int headings = 0;
		for (const auto& node : snapshot->Nodes)
		{
			if (node.Role != mocca::aria::Role::Heading)
			{
				continue;
			}

			headings++;
			ASSERT_TRUE(node.Props != nullptr);
			EXPECT_EQ(node.Props->Level.value_or(0), 3);
		}

		EXPECT_EQ(headings, 3);
	}

	TEST_F(AccordionTest, KeyboardTogglesFocusedTrigger)
	{
		AccordionRefs refs;
		auto controller = Accordion.Controller();

		AccordionProps props{};
		props.Controller = controller;

		auto* s = addAccordion(*this, refs, std::move(props));
		Tick();
		Tick();

		float closedY = refs.Second.Rect().Y;

		mtest::InputSequence{}.KeyDown(mocca::KeyCode::Tab).Flush(*s);
		Tick(2);

		mtest::InputSequence{}.KeyDown(mocca::KeyCode::Enter).Flush(*s);
		Tick(2);

		EXPECT_TRUE(controller.IsOpen("a"));
		EXPECT_GT(refs.Second.Rect().Y, closedY);

		mtest::InputSequence{}.KeyDown(mocca::KeyCode::Space).Flush(*s);
		mtest::InputSequence{}.KeyUp(mocca::KeyCode::Space).Flush(*s);
		Tick(2);

		EXPECT_FALSE(controller.IsOpen("a"));
	}

	TEST_F(AccordionTest, ControllerBeforeMountHarmless)
	{
		auto controller = Accordion.Controller();

		EXPECT_FALSE(controller.Bound());
		EXPECT_TRUE(controller.GetValue().empty());
		EXPECT_FALSE(controller.Open("a"));
		EXPECT_FALSE(controller.Close("a"));
		EXPECT_FALSE(controller.Toggle("a"));
		EXPECT_FALSE(controller.OpenAll());
		EXPECT_FALSE(controller.CloseAll());
		EXPECT_FALSE(controller.IsOpen("a"));

		controller.Focus();
	}

	TEST_F(AccordionTest, ControllerDrivesOneAccordion)
	{
		AccordionRefs refs;
		auto controller = Accordion.Controller();

		AccordionProps props{};
		props.Controller = controller;

		addAccordion(*this, refs, std::move(props));
		Tick();
		Tick();

		ASSERT_TRUE(controller.Bound());

		EXPECT_TRUE(controller.Open("b"));
		Tick();
		EXPECT_TRUE(controller.IsOpen("b"));
		EXPECT_FALSE(controller.IsOpen("a"));

		EXPECT_TRUE(controller.Toggle("b"));
		Tick();
		EXPECT_FALSE(controller.IsOpen("b"));

		EXPECT_TRUE(controller.Open("c"));
		Tick();
		EXPECT_TRUE(controller.IsOpen("c"));

		EXPECT_FALSE(controller.Open("c"));

		EXPECT_TRUE(controller.CloseAll());
		Tick();
		EXPECT_TRUE(controller.GetValue().empty());
	}

	TEST_F(AccordionTest, ControllerFocusMovesToTrigger)
	{
		AccordionRefs refs;
		auto controller = Accordion.Controller();

		AccordionProps props{};
		props.Controller = controller;

		auto* s = addAccordion(*this, refs, std::move(props));
		Tick();
		Tick();

		controller.Focus("b");
		Tick(2);

		EXPECT_EQ(s->GetFocusedNode(), refs.Second.Id());

		controller.Focus();
		Tick(2);

		EXPECT_EQ(s->GetFocusedNode(), refs.First.Id());
	}

	TEST_F(AccordionTest, ItemCallbackRunsBeforeAccordionCallback)
	{
		AccordionRefs refs;
		std::vector<std::string> order;

		AccordionProps props{};
		props.OnValueChange = [&order](
								  const std::vector<std::string>&,
								  mocca::behaviors::ChangeDetails&
							  ) -> void { order.emplace_back("accordion"); };

		auto* s = AddSurface(
			{.Width = 300, .Height = 400, .Title = "accordion-order"},
			[&refs, &order, props]() -> mocca::Element
			{
				AccordionProps local = props;
				local.Children = {
					item(
						"a",
						"Alpha",
						&refs.First,
						false,
						[&order](bool open, mocca::behaviors::ChangeDetails&)
							-> void
						{ order.emplace_back(open ? "a:open" : "a:close"); }
					),
					item(
						"b",
						"Bravo",
						&refs.Second,
						false,
						[&order](bool open, mocca::behaviors::ChangeDetails&)
							-> void
						{ order.emplace_back(open ? "b:open" : "b:close"); }
					),
				};

				return Accordion(local);
			}
		);

		Tick(2);

		clickTrigger(s, refs.First);
		Tick(2);

		ASSERT_EQ(order.size(), 2U);
		EXPECT_EQ(order[0], "a:open");
		EXPECT_EQ(order[1], "accordion");
	}

	TEST_F(AccordionTest, ClosingItemIsNotifiedWhenAnotherOpens)
	{
		AccordionRefs refs;
		std::vector<std::string> order;
		auto controller = Accordion.Controller();

		AccordionProps props{};
		props.Controller = controller;

		auto* s = AddSurface(
			{.Width = 300, .Height = 400, .Title = "accordion-swap"},
			[&refs, &order, props]() -> mocca::Element
			{
				AccordionProps local = props;
				local.Children = {
					item(
						"a",
						"Alpha",
						&refs.First,
						false,
						[&order](bool open, mocca::behaviors::ChangeDetails&)
							-> void
						{ order.emplace_back(open ? "a:open" : "a:close"); }
					),
					item(
						"b",
						"Bravo",
						&refs.Second,
						false,
						[&order](bool open, mocca::behaviors::ChangeDetails&)
							-> void
						{ order.emplace_back(open ? "b:open" : "b:close"); }
					),
				};

				return Accordion(local);
			}
		);

		Tick(2);

		clickTrigger(s, refs.First);
		Tick(2);
		order.clear();

		clickTrigger(s, refs.Second);
		Tick(2);

		ASSERT_EQ(order.size(), 2U);
		EXPECT_EQ(order[0], "a:close");
		EXPECT_EQ(order[1], "b:open");
		EXPECT_FALSE(controller.IsOpen("a"));
		EXPECT_TRUE(controller.IsOpen("b"));
	}

	TEST_F(AccordionTest, CancelFromItemAborts)
	{
		AccordionRefs refs;
		bool accordionCalled = false;
		auto controller = Accordion.Controller();

		AccordionProps props{};
		props.Controller = controller;
		props.OnValueChange = [&accordionCalled](
								  const std::vector<std::string>&,
								  mocca::behaviors::ChangeDetails&
							  ) -> void { accordionCalled = true; };

		auto* s = AddSurface(
			{.Width = 300, .Height = 400, .Title = "accordion-cancel"},
			[&refs, props]() -> mocca::Element
			{
				AccordionProps local = props;
				local.Children = {
					item(
						"a",
						"Alpha",
						&refs.First,
						false,
						[](bool open,
						   mocca::behaviors::ChangeDetails& details) -> void
						{
							if (open)
							{
								details.Cancel();
							}
						}
					),
					item("b", "Bravo", &refs.Second),
				};

				return Accordion(local);
			}
		);

		Tick(2);

		clickTrigger(s, refs.First);
		Tick(2);

		EXPECT_FALSE(controller.IsOpen("a"));
		EXPECT_FALSE(accordionCalled);
	}

	TEST_F(AccordionTest, CancelFromAccordionAborts)
	{
		AccordionRefs refs;
		auto controller = Accordion.Controller();

		AccordionProps props{};
		props.Controller = controller;
		props.OnValueChange = [](
								  const std::vector<std::string>&,
								  mocca::behaviors::ChangeDetails& details
							  ) -> void { details.Cancel(); };

		auto* s = addAccordion(*this, refs, std::move(props));
		Tick(2);

		clickTrigger(s, refs.First);
		Tick(2);

		EXPECT_FALSE(controller.IsOpen("a"));
		EXPECT_TRUE(controller.GetValue().empty());
	}

	TEST_F(AccordionTest, ControllerWriteReportsCancel)
	{
		AccordionRefs refs;
		auto controller = Accordion.Controller();

		AccordionProps props{};
		props.Controller = controller;
		props.OnValueChange = [](
								  const std::vector<std::string>&,
								  mocca::behaviors::ChangeDetails& details
							  ) -> void { details.Cancel(); };

		addAccordion(*this, refs, std::move(props));
		Tick(2);

		EXPECT_FALSE(controller.Open("a"));
		EXPECT_FALSE(controller.IsOpen("a"));

		EXPECT_FALSE(controller.Open("a"));
	}
}
