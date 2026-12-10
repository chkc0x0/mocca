#include "../TestSupport.h"
#include "behaviors/Collection.h"
#include "behaviors/Listbox.h"
#include "core/Hooks.h"
#include "core/NodeRef.h"
#include <string>
#include <vector>

namespace mtest
{
	using namespace mocca::behaviors;
	using ListboxTest = SurfaceTest;

	struct ListboxHarness
	{
		class Listbox Listbox;
		mocca::NodeRef* Container = nullptr;
		std::vector<mocca::NodeRef*> Options;
		std::vector<std::uint64_t> ObservedChanges;
		int ActiveChanges = 0;
	};

	auto listboxItems() -> Collection
	{
		return Collection::Flatten({
			{.Id = 1, .Text = "Apple"},
			{.Id = 2, .Text = "Apricot"},
			{.Id = 3, .Text = "Banana"},
			{.Id = 4, .Text = "Blueberry", .Disabled = true},
			{.Id = 5, .Text = "Cherry"},
		});
	}

	auto makeListboxSurface(
		SurfaceTest& test,
		ListboxHarness& out,
		const ListboxOptions& options
	) -> mocca::Surface*
	{
		return test.AddSurface(
			{.Width = 200, .Height = 200, .Title = "listbox"},
			[&out, options]() -> mocca::Element
			{
				out.Listbox = useListbox(options);
				out.Container = mocca::useNode();
				out.Options.clear();

				auto collection = out.Listbox.Collection();

				std::vector<mocca::Element> children;
				children.reserve(collection.Count());
				for (std::size_t i = 0; i < collection.Count(); ++i)
				{
					auto* ref = mocca::useNode();
					auto item = out.Listbox.Item(i, ref);
					out.Options.push_back(ref);

					children.push_back(
						mocca::box({
							.A11y = item.A11y,
							.Style =
								{
									mocca::styles::Width(
										mocca::styles::px(120)
									),
									mocca::styles::Height(
										mocca::styles::px(20)
									),
								},
							.Events = std::move(item.Events),
							.Ref = ref,
							.Focus = item.Focus,
						})
					);
				}

				return mocca::box({
					.A11y = out.Listbox.ContainerA11y("fruits"),
					.Style =
						{
							mocca::styles::Width(mocca::styles::px(200)),
							mocca::styles::Height(mocca::styles::px(200)),
							mocca::styles::FlexDirection(
								mocca::styles::FlexDirections::Column
							),
						},
					.Events = out.Listbox.Events(),
					.Children = std::move(children),
					.Ref = out.Container,
					.Focus = mocca::FocusMode::Tab,
				});
			}
		);
	}

	auto makeDefaultListbox(SurfaceTest& test, ListboxHarness& out)
		-> mocca::Surface*
	{
		return makeListboxSurface(
			test,
			out,
			{
				.DefaultValue = 0,
				.OnChange = [&out](std::uint64_t value, ChangeDetails&) -> void
				{ out.ObservedChanges.push_back(value); },
				.Items = listboxItems(),
				.OnActiveChange = [&out](int, const CollectionItem*) -> void
				{ out.ActiveChanges++; },
			}
		);
	}

	TEST_F(ListboxTest, ArrowKeysMoveActive)
	{
		ListboxHarness h;
		auto* s = makeDefaultListbox(*this, h);
		Tick();

		h.Container->Focus();
		Tick();

		EXPECT_EQ(h.Listbox.ActiveIndex(), 0);

		InputSequence{}.Key(mocca::KeyCode::Down).Flush(*s);
		Tick();
		EXPECT_EQ(h.Listbox.ActiveIndex(), 1);

		InputSequence{}.Key(mocca::KeyCode::Down).Flush(*s);
		Tick();
		EXPECT_EQ(h.Listbox.ActiveIndex(), 2);

		InputSequence{}.Key(mocca::KeyCode::Up).Flush(*s);
		Tick();
		EXPECT_EQ(h.Listbox.ActiveIndex(), 1);
	}

	TEST_F(ListboxTest, SkipsDisabledItems)
	{
		ListboxHarness h;
		auto* s = makeDefaultListbox(*this, h);
		Tick();

		h.Container->Focus();
		Tick();

		InputSequence{}.Key(mocca::KeyCode::End).Flush(*s);
		Tick();
		EXPECT_EQ(h.Listbox.ActiveIndex(), 4);

		InputSequence{}.Key(mocca::KeyCode::Home).Flush(*s);
		Tick();
		EXPECT_EQ(h.Listbox.ActiveIndex(), 0);
	}

	TEST_F(ListboxTest, HomeEndAndPage)
	{
		ListboxHarness h;
		auto* s = makeListboxSurface(
			*this,
			h,
			{
				.Items = listboxItems(),
				.PageSize = 2,
			}
		);
		Tick();

		h.Container->Focus();
		Tick();

		InputSequence{}.Key(mocca::KeyCode::PageDown).Flush(*s);
		Tick();
		EXPECT_EQ(h.Listbox.ActiveIndex(), 2);

		InputSequence{}.Key(mocca::KeyCode::PageUp).Flush(*s);
		Tick();
		EXPECT_EQ(h.Listbox.ActiveIndex(), 0);
	}

	TEST_F(ListboxTest, SelectionFollowsFocus)
	{
		ListboxHarness h;
		auto* s = makeDefaultListbox(*this, h);
		Tick();

		h.Container->Focus();
		Tick();

		InputSequence{}.Key(mocca::KeyCode::Down).Flush(*s);
		Tick();

		EXPECT_EQ(h.Listbox.Value(), 2U);
		ASSERT_FALSE(h.ObservedChanges.empty());
		EXPECT_EQ(h.ObservedChanges.back(), 2U);
	}

	TEST_F(ListboxTest, EnterCommitsActive)
	{
		ListboxHarness h;
		auto* s = makeListboxSurface(
			*this,
			h,
			{
				.OnChange = [&h](std::uint64_t value, ChangeDetails&) -> void
				{ h.ObservedChanges.push_back(value); },
				.Items = listboxItems(),
				.SelectionFollowsFocus = false,
			}
		);
		Tick();

		h.Container->Focus();
		Tick();

		InputSequence{}.Key(mocca::KeyCode::Down).Flush(*s);
		Tick();
		EXPECT_EQ(h.Listbox.Value(), 0U);
		ASSERT_TRUE(h.ObservedChanges.empty());

		InputSequence{}.Key(mocca::KeyCode::Enter).Flush(*s);
		Tick();
		EXPECT_EQ(h.Listbox.Value(), 2U);
	}

	TEST_F(ListboxTest, TypeaheadSetsActiveAndSelects)
	{
		ListboxHarness h;
		auto* s = makeDefaultListbox(*this, h);
		Tick();

		h.Container->Focus();
		Tick();

		commitText(*s, "b");
		Tick();
		EXPECT_EQ(h.Listbox.ActiveIndex(), 2);

		commitText(*s, "c");
		Tick();
		EXPECT_EQ(h.Listbox.ActiveIndex(), 4);
	}

	TEST_F(ListboxTest, ControlledSelectionDefersToCaller)
	{
		ListboxHarness h;
		std::uint64_t controlled = 1;

		auto* s = makeListboxSurface(
			*this,
			h,
			{
				.Value = controlled,
				.OnChange = [&h](std::uint64_t value, ChangeDetails&) -> void
				{ h.ObservedChanges.push_back(value); },
				.Items = listboxItems(),
			}
		);
		Tick();

		EXPECT_EQ(h.Listbox.Value(), 1U);

		h.Container->Focus();
		Tick();

		InputSequence{}.Key(mocca::KeyCode::Down).Flush(*s);
		Tick();

		EXPECT_EQ(h.Listbox.Value(), 1U);
		ASSERT_FALSE(h.ObservedChanges.empty());
		EXPECT_EQ(h.ObservedChanges.back(), 2U);
	}

	TEST_F(ListboxTest, VirtualFocusKeepsContainerFocused)
	{
		ListboxHarness h;
		auto* s = makeDefaultListbox(*this, h);
		Tick();

		h.Container->Focus();
		Tick();

		InputSequence{}.Key(mocca::KeyCode::Down).Flush(*s);
		Tick();

		EXPECT_EQ(s->GetFocusedNode(), h.Container->Id());
		EXPECT_EQ(h.Listbox.ActiveIndex(), 1);

		for (auto* ref : h.Options)
		{
			EXPECT_EQ(ref->IsFocused(), false);
		}
	}

	TEST_F(ListboxTest, DomIdsAreStableAndDistinct)
	{
		ListboxHarness h;
		auto* s = makeDefaultListbox(*this, h);
		Tick();

		auto first = h.Listbox.ItemDomId(1);
		auto second = h.Listbox.ItemDomId(2);
		EXPECT_NE(first, 0U);
		EXPECT_NE(first, second);

		h.Container->Focus();
		Tick();
		InputSequence{}.Key(mocca::KeyCode::Down).Flush(*s);
		Tick();

		EXPECT_EQ(h.Listbox.ItemDomId(1), first);
	}

	TEST_F(ListboxTest, ActiveDescendantResolves)
	{
		ListboxHarness h;
		auto* s = makeDefaultListbox(*this, h);
		Tick();

		h.Container->Focus();
		Tick();

		InputSequence{}.Key(mocca::KeyCode::Down).Flush(*s);
		Tick();

		auto snap = snapshotOf(*s);
		const auto* container = findRole(*snap, mocca::aria::Role::ListBox);
		ASSERT_NE(container, nullptr);

		const auto* active =
			findA11yPropsId(*snap, h.Listbox.ItemDomId(h.Listbox.ActiveId()));
		ASSERT_NE(active, nullptr);
		EXPECT_EQ(container->ActiveDescendant, active->Id);
	}

	TEST_F(ListboxTest, OptionRolesAndSelection)
	{
		ListboxHarness h;
		auto* s = makeDefaultListbox(*this, h);
		Tick();

		auto snap = snapshotOf(*s);
		auto options = findAllOfRole(*snap, mocca::aria::Role::ListBoxOption);
		EXPECT_EQ(options.size(), 5U);

		h.Container->Focus();
		Tick();
		InputSequence{}.Key(mocca::KeyCode::Down).Flush(*s);
		Tick();

		auto snap2 = snapshotOf(*s);
		auto options2 = findAllOfRole(*snap2, mocca::aria::Role::ListBoxOption);
		int selected = 0;
		for (const auto* option : options2)
		{
			if (option->Props != nullptr)
			{
				auto isSelected = option->Props->Selected;
				if (isSelected.has_value() && *isSelected)
				{
					selected++;
					EXPECT_EQ(option->Props->Name, "Apricot");
				}
			}
		}
		EXPECT_EQ(selected, 1);
	}

	TEST_F(ListboxTest, ClickSelectsItem)
	{
		ListboxHarness h;
		auto* s = makeDefaultListbox(*this, h);
		Tick();

		click(*s, 20.0F, 45.0F);
		Tick();

		EXPECT_EQ(h.Listbox.Value(), 3U);
		EXPECT_EQ(h.Listbox.ActiveIndex(), 2);
	}
}
