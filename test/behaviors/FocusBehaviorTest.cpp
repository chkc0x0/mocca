#include "../TestSupport.h"
#include "behaviors/Focus.h"
#include "core/Hooks.h"
#include "core/NodeRef.h"
#include <functional>

namespace mtest
{
	using namespace mocca::behaviors;
	using FocusBehaviorTest = SurfaceTest;

	struct RovingHarness
	{
		RovingFocus Roving;
		mocca::NodeRef* Container = nullptr;
		std::vector<mocca::NodeRef*> Items;
		std::vector<mocca::FocusMode> Modes;
	};

	auto makeRovingSurface(
		SurfaceTest& test,
		RovingHarness& out,
		std::vector<bool> disabled,
		const RovingFocusOptions& options = {}
	) -> mocca::Surface*
	{
		return test.AddSurface(
			{.Width = 200, .Height = 200, .Title = "roving"},
			[&out, disabled = std::move(disabled), options]() -> mocca::Element
			{
				out.Roving = useRovingFocus(options);
				out.Container = mocca::useNode();
				out.Items.clear();
				out.Modes.clear();

				std::vector<mocca::Element> children;
				children.reserve(disabled.size());
				for (bool i : disabled)
				{
					auto* ref = mocca::useNode();
					auto item = out.Roving.Item(ref, i);
					out.Items.push_back(ref);
					out.Modes.push_back(item.Focus);

					children.push_back(
						mocca::box(
							mocca::BoxDescriptor{
								.Style =
									{
										mocca::styles::Width(
											mocca::styles::px(60)
										),
										mocca::styles::Height(
											mocca::styles::px(20)
										),
									},
								.Events = std::move(item.Events),
								.Ref = ref,
								.Focus = item.Focus,
							}
						)
					);
				}

				return mocca::box(
					mocca::BoxDescriptor{
						.Events = out.Roving.Events(),
						.Children = std::move(children),
						.Ref = out.Container,
						.Focus = mocca::FocusMode::Tab,
					}
				);
			}
		);
	}

	struct VisibleHarness
	{
		mocca::NodeRef* A = nullptr;
		mocca::NodeRef* B = nullptr;
		bool AVisible = false;
		bool BVisible = false;
	};

	struct ScopeHarness
	{
		FocusScope Scope;
		mocca::NodeRef* Root = nullptr;
		std::vector<mocca::NodeRef*> Items;
	};

	struct RestoreHarness
	{
		mocca::NodeRef* Outside = nullptr;
		mocca::NodeRef* Inside = nullptr;
		std::function<void(bool)> SetOpen;
	};

	struct RecoveryHarness
	{
		mocca::NodeRef* First = nullptr;
		mocca::NodeRef* Second = nullptr;
		std::function<void(bool)> SetShowSecond;
	};

	auto itemElement(mocca::NodeRef* ref) -> mocca::Element
	{
		return mocca::box(
			mocca::BoxDescriptor{
				.Style =
					{
						mocca::styles::Width(mocca::styles::px(40)),
						mocca::styles::Height(mocca::styles::px(20)),
					},
				.Ref = ref,
				.Focus = mocca::FocusMode::Tab,
			}
		);
	}

	TEST_F(FocusBehaviorTest, RovingVerticalArrows)
	{
		RovingHarness h;
		auto* s = makeRovingSurface(*this, h, {false, false, false});
		Tick();

		h.Items[0]->Focus();
		Tick();

		InputSequence{}.Key(mocca::KeyCode::Down).Flush(*s);
		EXPECT_EQ(s->GetFocusedNode(), h.Items[1]->Id());

		InputSequence{}.Key(mocca::KeyCode::Down).Flush(*s);
		EXPECT_EQ(s->GetFocusedNode(), h.Items[2]->Id());

		InputSequence{}.Key(mocca::KeyCode::Up).Flush(*s);
		EXPECT_EQ(s->GetFocusedNode(), h.Items[1]->Id());

		InputSequence{}.Key(mocca::KeyCode::Right).Flush(*s);
		EXPECT_EQ(s->GetFocusedNode(), h.Items[1]->Id());
	}

	TEST_F(FocusBehaviorTest, RovingHorizontalArrows)
	{
		RovingHarness h;
		auto* s = makeRovingSurface(
			*this,
			h,
			{false, false, false},
			{.Orientation = mocca::styles::Orientation::Horizontal}
		);
		Tick();

		h.Items[0]->Focus();
		Tick();

		InputSequence{}.Key(mocca::KeyCode::Down).Flush(*s);
		EXPECT_EQ(s->GetFocusedNode(), h.Items[0]->Id());

		InputSequence{}.Key(mocca::KeyCode::Right).Flush(*s);
		EXPECT_EQ(s->GetFocusedNode(), h.Items[1]->Id());

		InputSequence{}.Key(mocca::KeyCode::Left).Flush(*s);
		EXPECT_EQ(s->GetFocusedNode(), h.Items[0]->Id());
	}

	TEST_F(FocusBehaviorTest, RovingSkipsDisabledAndLoops)
	{
		RovingHarness h;
		auto* s = makeRovingSurface(*this, h, {false, true, false});
		Tick();

		h.Items[0]->Focus();
		Tick();

		InputSequence{}.Key(mocca::KeyCode::Down).Flush(*s);
		EXPECT_EQ(s->GetFocusedNode(), h.Items[2]->Id());

		InputSequence{}.Key(mocca::KeyCode::Down).Flush(*s);
		EXPECT_EQ(s->GetFocusedNode(), h.Items[0]->Id());
	}

	TEST_F(FocusBehaviorTest, RovingStopsAtEndNoLoop)
	{
		RovingHarness h;
		auto* s =
			makeRovingSurface(*this, h, {false, false, false}, {.Loop = false});
		Tick();

		h.Items[2]->Focus();
		Tick();

		InputSequence{}.Key(mocca::KeyCode::Down).Flush(*s);
		EXPECT_EQ(s->GetFocusedNode(), h.Items[2]->Id());

		InputSequence{}.Key(mocca::KeyCode::Up).Flush(*s);
		EXPECT_EQ(s->GetFocusedNode(), h.Items[1]->Id());
	}

	TEST_F(FocusBehaviorTest, RovingHomeEndAndPages)
	{
		RovingHarness h;
		auto* s = makeRovingSurface(
			*this,
			h,
			{false, false, false, false, false},
			{.PageSize = 2}
		);
		Tick();

		h.Items[1]->Focus();
		Tick();

		InputSequence{}.Key(mocca::KeyCode::End).Flush(*s);
		EXPECT_EQ(s->GetFocusedNode(), h.Items[4]->Id());

		InputSequence{}.Key(mocca::KeyCode::Home).Flush(*s);
		EXPECT_EQ(s->GetFocusedNode(), h.Items[0]->Id());

		InputSequence{}.Key(mocca::KeyCode::PageDown).Flush(*s);
		EXPECT_EQ(s->GetFocusedNode(), h.Items[2]->Id());

		InputSequence{}.Key(mocca::KeyCode::PageDown).Flush(*s);
		EXPECT_EQ(s->GetFocusedNode(), h.Items[4]->Id());

		InputSequence{}.Key(mocca::KeyCode::PageDown).Flush(*s);
		EXPECT_EQ(s->GetFocusedNode(), h.Items[4]->Id());

		InputSequence{}.Key(mocca::KeyCode::PageUp).Flush(*s);
		EXPECT_EQ(s->GetFocusedNode(), h.Items[2]->Id());
	}

	TEST_F(FocusBehaviorTest, RovingKeepsOneTabStop)
	{
		RovingHarness h;
		(void)makeRovingSurface(*this, h, {false, false, false, false});
		Tick();

		ASSERT_EQ(h.Modes.size(), 4U);
		EXPECT_EQ(h.Modes[0], mocca::FocusMode::Tab);
		EXPECT_EQ(h.Modes[1], mocca::FocusMode::Program);
		EXPECT_EQ(h.Modes[2], mocca::FocusMode::Program);
		EXPECT_EQ(h.Modes[3], mocca::FocusMode::Program);

		h.Items[2]->Focus();
		Tick();

		EXPECT_EQ(h.Modes[0], mocca::FocusMode::Program);
		EXPECT_EQ(h.Modes[2], mocca::FocusMode::Tab);
	}

	TEST_F(FocusBehaviorTest, FocusVisibleFollowsInputSource)
	{
		VisibleHarness h;

		auto* s = AddSurface(
			{.Width = 200, .Height = 200, .Title = "visible"},
			[&h]() -> mocca::Element
			{
				auto* a = mocca::useNode();
				auto* b = mocca::useNode();
				h.A = a;
				h.B = b;
				h.AVisible = useFocusVisible(a);
				h.BVisible = useFocusVisible(b);

				return mocca::box(
					mocca::BoxDescriptor{
						.Style =
							{
								mocca::styles::Width(mocca::styles::px(200)),
								mocca::styles::Height(mocca::styles::px(200)),
							},
						.Children = {
							mocca::box(
								mocca::BoxDescriptor{
									.Style =
										{
											mocca::styles::Width(
												mocca::styles::px(80)
											),
											mocca::styles::Height(
												mocca::styles::px(30)
											),
										},
									.Ref = a,
									.Focus = mocca::FocusMode::Tab,
								}
							),
							mocca::box(
								mocca::BoxDescriptor{
									.Style =
										{
											mocca::styles::Width(
												mocca::styles::px(80)
											),
											mocca::styles::Height(
												mocca::styles::px(30)
											),
										},
									.Ref = b,
									.Focus = mocca::FocusMode::Tab,
								}
							),
						},
					}
				);
			}
		);

		Tick();

		click(*s, 10.0F, 10.0F);
		Tick();

		EXPECT_EQ(s->GetFocusedNode(), h.A->Id());
		EXPECT_FALSE(h.AVisible);
		EXPECT_FALSE(h.BVisible);

		pressKey(*s, mocca::KeyCode::A);
		Tick();

		EXPECT_EQ(s->GetFocusedNode(), h.A->Id());
		EXPECT_TRUE(h.AVisible);
		EXPECT_FALSE(h.BVisible);

		pressKey(*s, mocca::KeyCode::Tab);
		Tick();

		EXPECT_EQ(s->GetFocusedNode(), h.B->Id());
		EXPECT_FALSE(h.AVisible);
		EXPECT_TRUE(h.BVisible);
	}

	TEST_F(FocusBehaviorTest, TabRepeatsAdvanceFocus)
	{
		ScopeHarness h;

		auto* s = AddSurface(
			{.Width = 200, .Height = 200, .Title = "repeat-tab"},
			[&h]() -> mocca::Element
			{
				auto* first = mocca::useNode();
				auto* second = mocca::useNode();
				auto* third = mocca::useNode();

				h.Items = {first, second, third};

				return mocca::box(
					mocca::BoxDescriptor{
						.Children = {
							itemElement(first),
							itemElement(second),
							itemElement(third),
						},
					}
				);
			}
		);

		Tick();

		h.Items[0]->Focus();
		Tick();

		InputSequence{}.KeyDown(mocca::KeyCode::Tab).Flush(*s);
		EXPECT_EQ(s->GetFocusedNode(), h.Items[1]->Id());

		InputSequence{}.KeyRepeat(mocca::KeyCode::Tab).Flush(*s);
		EXPECT_EQ(s->GetFocusedNode(), h.Items[2]->Id());

		InputSequence{}.KeyRepeat(mocca::KeyCode::Tab).Flush(*s);
		EXPECT_EQ(s->GetFocusedNode(), h.Items[0]->Id());
	}

	TEST_F(FocusBehaviorTest, FocusScopeTrapsTab)
	{
		ScopeHarness h;

		auto* s = AddSurface(
			{.Width = 200, .Height = 200, .Title = "scope"},
			[&h]() -> mocca::Element
			{
				auto* root = mocca::useNode();
				auto* first = mocca::useNode();
				auto* second = mocca::useNode();
				auto* third = mocca::useNode();

				h.Root = root;
				h.Items = {first, second, third};
				h.Scope = useFocusScope(
					{.Ref = root, .Active = true, .Trap = true}
				);

				return mocca::box(
					mocca::BoxDescriptor{
						.Events = h.Scope.Events(),
						.Children =
							{
								itemElement(first),
								itemElement(second),
								itemElement(third),
							},
						.Ref = root,
					}
				);
			}
		);

		Tick();

		h.Items[0]->Focus();
		Tick();

		pressKey(*s, mocca::KeyCode::Tab);
		EXPECT_EQ(s->GetFocusedNode(), h.Items[1]->Id());

		pressKey(*s, mocca::KeyCode::Tab);
		EXPECT_EQ(s->GetFocusedNode(), h.Items[2]->Id());

		pressKey(*s, mocca::KeyCode::Tab);
		EXPECT_EQ(s->GetFocusedNode(), h.Items[0]->Id());

		mocca::Modifiers shift{.Shift = true};
		pressKey(*s, mocca::KeyCode::Tab, shift);
		EXPECT_EQ(s->GetFocusedNode(), h.Items[2]->Id());
	}

	TEST_F(FocusBehaviorTest, FocusScopeSavesAndRestores)
	{
		RestoreHarness h;

		auto* s = AddSurface(
			{.Width = 200, .Height = 200, .Title = "restore"},
			[&h]() -> mocca::Element
			{
				auto [open, setOpen] = mocca::useState(false);
				h.SetOpen = [setOpen](bool value) -> void { setOpen(value); };

				auto* outside = mocca::useNode();
				auto* root = mocca::useNode();
				auto* inside = mocca::useNode();

				h.Outside = outside;
				h.Inside = inside;

				auto scope = useFocusScope({
					.Ref = root,
					.Active = open,
					.Trap = true,
					.AutoFocus = true,
				});

				return mocca::box(
					mocca::BoxDescriptor{
						.Children = {
							itemElement(outside),
							mocca::box(
								mocca::BoxDescriptor{
									.Events = scope.Events(),
									.Children = {itemElement(inside)},
									.Ref = root,
								}
							),
						},
					}
				);
			}
		);

		Tick();

		h.Outside->Focus();
		Tick();
		ASSERT_EQ(s->GetFocusedNode(), h.Outside->Id());

		h.SetOpen(true);
		Tick();

		EXPECT_EQ(s->GetFocusedNode(), h.Inside->Id());

		h.SetOpen(false);
		Tick();

		EXPECT_EQ(s->GetFocusedNode(), h.Outside->Id());
	}

	TEST_F(FocusBehaviorTest, FocusScopeRecoversRemovedFocus)
	{
		RecoveryHarness h;

		auto* s = AddSurface(
			{.Width = 200, .Height = 200, .Title = "recovery"},
			[&h]() -> mocca::Element
			{
				auto [show, setShow] = mocca::useState(true);
				h.SetShowSecond = [setShow](bool value) -> void
				{ setShow(value); };

				auto* root = mocca::useNode();
				auto* first = mocca::useNode();
				auto* second = mocca::useNode();

				h.First = first;
				h.Second = second;

				auto scope = useFocusScope(
					{.Ref = root, .Active = true, .Trap = true}
				);

				std::vector<mocca::Element> children;
				children.push_back(itemElement(first));
				if (show)
				{
					children.push_back(itemElement(second));
				}

				return mocca::box(
					mocca::BoxDescriptor{
						.Events = scope.Events(),
						.Children = std::move(children),
						.Ref = root,
					}
				);
			}
		);

		Tick();

		h.Second->Focus();
		Tick();

		EXPECT_EQ(s->GetFocusedNode(), h.Second->Id());

		h.SetShowSecond(false);
		Tick();

		EXPECT_EQ(s->GetFocusedNode(), h.First->Id());
	}

	TEST_F(FocusBehaviorTest, ParentNodeNotFocusedWhileChildSurfaceHasFocus)
	{
		mocca::NodeRef* outside = nullptr;
		mocca::NodeRef* inside = nullptr;

		auto* parent = AddSurface(
			{.Width = 200, .Height = 200, .Title = "focus-parent"},
			[&]() -> mocca::Element
			{
				outside = mocca::useNode();
				return itemElement(outside);
			}
		);

		(void)AddChildSurface(
			parent,
			{.Width = 100, .Height = 100, .Title = "focus-child"},
			[&]() -> mocca::Element
			{
				inside = mocca::useNode();
				return itemElement(inside);
			}
		);
		Tick();

		parent
			->FocusNode(outside->Id(), mocca::FocusReason::Programmatic, true);
		Tick();
		EXPECT_TRUE(outside->IsFocused());

		parent->FocusNodeAnywhere(
			inside->Id(),
			mocca::FocusReason::Keyboard,
			true
		);
		Tick(2);

		EXPECT_TRUE(inside->IsFocused());
		EXPECT_FALSE(outside->IsFocused());

		typeText(*parent, "a");
		Tick();
		EXPECT_FALSE(outside->IsFocusVisible());
	}
}
