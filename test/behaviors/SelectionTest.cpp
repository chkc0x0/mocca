#include "../TestSupport.h"
#include "behaviors/Selection.h"
#include "core/Hooks.h"
#include "core/NodeRef.h"
#include <cstdint>
#include <optional>
#include <vector>

namespace mtest
{
	using namespace mocca::behaviors;
	using SelectionTest = SurfaceTest;

	struct SelectionHarness
	{
		class Selection<int> Selection;
		std::vector<std::vector<int>> Changes;
	};

	auto makeSelectionSurface(
		SurfaceTest& test,
		SelectionHarness& out,
		const SelectionOptions<int>& options
	) -> mocca::Surface*
	{
		return test.AddSurface(
			{.Width = 100, .Height = 100, .Title = "selection"},
			[&out, options]() -> mocca::Element
			{
				out.Selection = useSelection<int>(options);
				return box(10, 10);
			}
		);
	}

	TEST_F(SelectionTest, ReplaceMode)
	{
		SelectionHarness h;
		auto* s = makeSelectionSurface(
			*this,
			h,
			{
				.DefaultValue = {5},
				.Order = {1, 2, 3, 4},
				.Mode = SelectionMode::Replace,
			}
		);
		Tick();
		ASSERT_NE(s, nullptr);

		ChangeDetails details{};
		EXPECT_TRUE(h.Selection.Select(3, details));
		Tick();

		EXPECT_EQ(h.Selection.Selected(), (std::vector<int>{3}));
		ASSERT_TRUE(h.Selection.Anchor().has_value());
		EXPECT_EQ(*h.Selection.Anchor(), 3);
		ASSERT_TRUE(h.Selection.Active().has_value());
		EXPECT_EQ(*h.Selection.Active(), 3);
	}

	TEST_F(SelectionTest, ToggleMode)
	{
		SelectionHarness h;
		auto* s = makeSelectionSurface(
			*this,
			h,
			{
				.Order = {1, 2, 3},
				.Mode = SelectionMode::Toggle,
			}
		);
		Tick();
		ASSERT_NE(s, nullptr);

		ChangeDetails details{};
		EXPECT_TRUE(h.Selection.Select(2, details));
		EXPECT_TRUE(h.Selection.Select(3, details));
		EXPECT_EQ(h.Selection.Selected(), (std::vector<int>{2, 3}));

		EXPECT_TRUE(h.Selection.Select(2, details));
		EXPECT_EQ(h.Selection.Selected(), (std::vector<int>{3}));
		EXPECT_TRUE(h.Selection.Contains(3));
		EXPECT_FALSE(h.Selection.Contains(2));
	}

	TEST_F(SelectionTest, RangeModeUsesAnchor)
	{
		SelectionHarness h;
		auto* s = makeSelectionSurface(
			*this,
			h,
			{
				.Order = {1, 2, 3, 4, 5},
				.Mode = SelectionMode::Range,
			}
		);
		Tick();
		ASSERT_NE(s, nullptr);

		ChangeDetails details{};
		EXPECT_TRUE(h.Selection.Select(2, SelectionMode::Replace, details));
		EXPECT_TRUE(h.Selection.Select(4, details));
		EXPECT_EQ(h.Selection.Selected(), (std::vector<int>{2, 3, 4}));

		EXPECT_TRUE(h.Selection.Select(1, details));
		EXPECT_EQ(h.Selection.Selected(), (std::vector<int>{1, 2}));
	}

	TEST_F(SelectionTest, AdditiveRange)
	{
		SelectionHarness h;
		auto* s = makeSelectionSurface(
			*this,
			h,
			{
				.Order = {1, 2, 3, 4},
				.Mode = SelectionMode::Replace,
			}
		);
		Tick();
		ASSERT_NE(s, nullptr);

		ChangeDetails details{};
		EXPECT_TRUE(h.Selection.Select(4, details));
		EXPECT_TRUE(h.Selection.ExtendTo(2, true, details));

		EXPECT_EQ(h.Selection.Count(), 3U);
		EXPECT_TRUE(h.Selection.Contains(2));
		EXPECT_TRUE(h.Selection.Contains(3));
		EXPECT_TRUE(h.Selection.Contains(4));
	}

	TEST_F(SelectionTest, SelectAllAndClear)
	{
		SelectionHarness h;
		auto* s = makeSelectionSurface(
			*this,
			h,
			{
				.Order = {1, 2, 3, 4},
			}
		);
		Tick();
		ASSERT_NE(s, nullptr);

		ChangeDetails details{};
		EXPECT_TRUE(h.Selection.SelectAll(details));
		Tick();
		EXPECT_EQ(h.Selection.Selected(), (std::vector<int>{1, 2, 3, 4}));

		EXPECT_TRUE(h.Selection.Clear(details));
		Tick();
		EXPECT_TRUE(h.Selection.Empty());
	}

	TEST_F(SelectionTest, ControlledDefersToCaller)
	{
		SelectionHarness h;
		auto* s = makeSelectionSurface(
			*this,
			h,
			{
				.Value = std::vector<int>{1},
				.OnChange = [&h](const std::vector<int>& next, ChangeDetails&)
				{ h.Changes.push_back(next); },
			}
		);
		Tick();
		ASSERT_NE(s, nullptr);

		ChangeDetails details{};
		EXPECT_TRUE(h.Selection.Select(2, details));
		ASSERT_FALSE(h.Changes.empty());
		EXPECT_EQ(h.Changes.back(), (std::vector<int>{2}));

		Tick();
		EXPECT_EQ(h.Selection.Selected(), (std::vector<int>{1}));
	}

	TEST_F(SelectionTest, ChangeCallbackCanCancel)
	{
		SelectionHarness h;
		auto* s = makeSelectionSurface(
			*this,
			h,
			{
				.OnChange = [](const std::vector<int>& next,
							   ChangeDetails& details) -> void
				{
					if (next.size() > 2)
					{
						details.Cancel();
					}
				},
				.Order = {1, 2, 3},
			}
		);
		Tick();
		ASSERT_NE(s, nullptr);

		ChangeDetails details{};
		EXPECT_FALSE(h.Selection.SelectAll(details));
		EXPECT_TRUE(h.Selection.Empty());

		ChangeDetails accepted{};
		EXPECT_TRUE(h.Selection.Select(2, accepted));
		EXPECT_EQ(h.Selection.Selected(), (std::vector<int>{2}));
	}

	TEST_F(SelectionTest, ModeFromModifiers)
	{
		EXPECT_EQ(
			selectionModeFromModifiers({.Shift = true}),
			SelectionMode::Range
		);
		EXPECT_EQ(
			selectionModeFromModifiers({.Ctrl = true}),
			SelectionMode::Toggle
		);
		EXPECT_EQ(selectionModeFromModifiers({}), SelectionMode::Replace);
	}

	TEST_F(SelectionTest, OrderFromCollection)
	{
		auto collection = Collection::Flatten({
			{.Id = 7, .Text = "seven"},
			{.Id = 3, .Text = "three"},
		});

		EXPECT_EQ(
			selectionOrderFromCollection(collection),
			(std::vector<std::uint64_t>{7, 3})
		);
	}

	struct LassoHarness
	{
		class Lasso Lasso;
		class Selection<std::uint64_t> Selection;
		mocca::NodeRef* Container = nullptr;
		std::vector<mocca::NodeRef*> Items;
		std::vector<std::vector<std::uint64_t>> Commits;
		std::vector<LassoOperation> Operations;
	};

	auto makeLassoSurface(SurfaceTest& test, LassoHarness& out)
		-> mocca::Surface*
	{
		return test.AddSurface(
			{.Width = 200, .Height = 200, .Title = "lasso"},
			[&out]() -> mocca::Element
			{
				auto* container = mocca::useNode();

				auto selection = useSelection<std::uint64_t>({
					.Order = {1, 2, 3},
				});

				auto lasso = useLasso({
					.Container = container,
					.OnSelect = [&out, selection](
									const std::vector<std::uint64_t>& hits,
									LassoOperation operation,
									ChangeDetails& details
								) mutable -> void
					{
						applyLassoSelection(
							selection,
							hits,
							operation,
							details
						);
						out.Commits.push_back(hits);
						out.Operations.push_back(operation);
					},
				});

				out.Container = container;
				out.Lasso = lasso;
				out.Items.clear();

				std::vector<mocca::Element> children;
				for (std::uint64_t id = 1; id <= 3; ++id)
				{
					auto* ref = mocca::useNode();
					lasso.Item(id, ref);
					out.Items.push_back(ref);

					children.push_back(
						mocca::box({
							.Style =
								{
									mocca::styles::Width(
										mocca::styles::px(100)
									),
									mocca::styles::Height(
										mocca::styles::px(20)
									),
								},
							.Ref = ref,
						})
					);
				}

				out.Selection = std::move(selection);

				return mocca::box({
					.Style =
						{
							mocca::styles::Width(mocca::styles::px(200)),
							mocca::styles::Height(mocca::styles::px(200)),
							mocca::styles::FlexDirection(
								mocca::styles::FlexDirections::Column
							),
						},
					.Events = lasso.Events(),
					.Children = std::move(children),
					.Ref = container,
				});
			}
		);
	}

	TEST_F(SelectionTest, LassoSelectsIntersectingItems)
	{
		LassoHarness h;
		auto* s = makeLassoSurface(*this, h);
		Tick();
		ASSERT_NE(s, nullptr);

		InputSequence{}.Down(1.0F, 1.0F).Flush(*s);
		InputSequence{}.Move(100.0F, 39.0F).Flush(*s);
		Tick();

		EXPECT_EQ(h.Selection.Selected(), (std::vector<std::uint64_t>{1, 2}));
		ASSERT_FALSE(h.Commits.empty());
		EXPECT_EQ(h.Commits.back(), (std::vector<std::uint64_t>{1, 2}));
	}

	TEST_F(SelectionTest, LassoIsAdditiveWithShift)
	{
		LassoHarness h;
		auto* s = makeLassoSurface(*this, h);
		Tick();
		ASSERT_NE(s, nullptr);

		InputSequence{}.Down(1.0F, 1.0F).Flush(*s);
		InputSequence{}.Move(100.0F, 39.0F).Flush(*s);
		InputSequence{}.Up(100.0F, 39.0F).Flush(*s);
		Tick();

		InputSequence{}.Down(1.0F, 41.0F, 0, {.Shift = true}).Flush(*s);
		InputSequence{}.Move(100.0F, 59.0F).Flush(*s);
		InputSequence{}.Up(100.0F, 59.0F).Flush(*s);
		Tick();

		EXPECT_EQ(
			h.Selection.Selected(),
			(std::vector<std::uint64_t>{1, 2, 3})
		);
		EXPECT_EQ(h.Operations.back(), LassoOperation::Add);
	}

	TEST_F(SelectionTest, LassoIsSubtractiveWithAlt)
	{
		LassoHarness h;
		auto* s = makeLassoSurface(*this, h);
		Tick();
		ASSERT_NE(s, nullptr);

		InputSequence{}.Down(1.0F, 1.0F).Flush(*s);
		InputSequence{}.Move(100.0F, 59.0F).Flush(*s);
		InputSequence{}.Up(100.0F, 59.0F).Flush(*s);
		Tick();
		ASSERT_EQ(
			h.Selection.Selected(),
			(std::vector<std::uint64_t>{1, 2, 3})
		);

		InputSequence{}.Down(1.0F, 21.0F, 0, {.Alt = true}).Flush(*s);
		InputSequence{}.Move(100.0F, 39.0F).Flush(*s);
		InputSequence{}.Up(100.0F, 39.0F).Flush(*s);
		Tick();

		EXPECT_EQ(h.Selection.Selected(), (std::vector<std::uint64_t>{1, 3}));
		EXPECT_EQ(h.Operations.back(), LassoOperation::Subtract);
	}

	TEST_F(SelectionTest, LassoSkipsDisabledItems)
	{
		mocca::NodeRef* first = nullptr;
		mocca::NodeRef* second = nullptr;
		Lasso lasso;
		std::vector<std::uint64_t> hits;

		auto* s = AddSurface(
			{.Width = 100, .Height = 100, .Title = "lasso-disabled"},
			[&]() -> mocca::Element
			{
				auto* container = mocca::useNode();
				lasso = useLasso({
					.Container = container,
					.OnSelect = [&hits](
									const std::vector<std::uint64_t>& selected,
									LassoOperation,
									ChangeDetails&
								) -> void { hits = selected; },
				});

				first = mocca::useNode();
				second = mocca::useNode();
				lasso.Item(1, first, true);
				lasso.Item(2, second);

				return mocca::box({
					.Style =
						{
							mocca::styles::Width(mocca::styles::px(100)),
							mocca::styles::Height(mocca::styles::px(100)),
							mocca::styles::FlexDirection(
								mocca::styles::FlexDirections::Column
							),
						},
					.Events = lasso.Events(),
					.Children =
						{
							mocca::box({
								.Style =
									{
										mocca::styles::Width(
											mocca::styles::px(100)
										),
										mocca::styles::Height(
											mocca::styles::px(20)
										),
									},
								.Ref = first,
							}),
							mocca::box({
								.Style =
									{
										mocca::styles::Width(
											mocca::styles::px(100)
										),
										mocca::styles::Height(
											mocca::styles::px(20)
										),
									},
								.Ref = second,
							}),
						},
					.Ref = container,
				});
			}
		);
		Tick();
		ASSERT_NE(s, nullptr);

		InputSequence{}.Down(1.0F, 1.0F).Flush(*s);
		InputSequence{}.Move(100.0F, 39.0F).Flush(*s);
		Tick();

		EXPECT_EQ(hits, (std::vector<std::uint64_t>{2}));
	}

	struct ScrollLassoHarness
	{
		class Lasso Lasso;
		mocca::NodeRef* Container = nullptr;
		std::vector<mocca::NodeRef*> Items;
	};

	auto makeScrollableLassoSurface(SurfaceTest& test, ScrollLassoHarness& out)
		-> mocca::Surface*
	{
		return test.AddSurface(
			{.Width = 100, .Height = 100, .Title = "lasso-scroll"},
			[&out]() -> mocca::Element
			{
				auto* container = mocca::useNode();

				auto lasso = useLasso({
					.Container = container,
					.AutoScroll = true,
					.ScrollEdge = 24.0F,
					.ScrollStep = 0.0F,
					.ScrollSpeed = 600.0F,
				});

				out.Container = container;
				out.Lasso = lasso;
				out.Items.clear();

				std::vector<mocca::Element> rows;
				for (std::uint64_t id = 1; id <= 10; ++id)
				{
					auto* ref = mocca::useNode();
					lasso.Item(id, ref);
					out.Items.push_back(ref);

					rows.push_back(
						mocca::box({
							.Style =
								{
									mocca::styles::Width(
										mocca::styles::px(100)
									),
									mocca::styles::Height(
										mocca::styles::px(20)
									),
									mocca::styles::FlexShrink(0.0F),
								},
							.Ref = ref,
						})
					);
				}

				return mocca::box({
					.Style =
						{
							mocca::styles::Width(mocca::styles::px(100)),
							mocca::styles::Height(mocca::styles::px(100)),
							mocca::styles::FlexDirection(
								mocca::styles::FlexDirections::Column
							),
							mocca::styles::Overflow(
								mocca::styles::OverflowType::Scroll
							),
						},
					.Events = lasso.Events(),
					.Children =
						{
							mocca::box({
								.Style =
									{
										mocca::styles::Width(
											mocca::styles::px(100)
										),
										mocca::styles::Height(
											mocca::styles::px(200)
										),
										mocca::styles::FlexShrink(0.0F),
										mocca::styles::FlexDirection(
											mocca::styles::FlexDirections::
												Column
										),
									},
								.Children = std::move(rows),
							}),
						},
					.Ref = container,
				});
			}
		);
	}

	TEST_F(SelectionTest, LassoAutoScrolls)
	{
		ScrollLassoHarness h;
		auto* s = makeScrollableLassoSurface(*this, h);
		Tick();
		ASSERT_NE(s, nullptr);
		ASSERT_EQ(h.Items.size(), 10U);

		InputSequence{}.Down(1.0F, 1.0F).Flush(*s);
		InputSequence{}.Move(50.0F, 95.0F).Flush(*s);
		Tick();

		float before = h.Items[4]->Rect().Y;
		EXPECT_FLOAT_EQ(before, 80.0F);

		h.Lasso.Update(0.1);
		float after = h.Items[4]->Rect().Y;
		EXPECT_LT(after, before);
		EXPECT_FLOAT_EQ(after, before - 60.0F);
	}

	TEST_F(SelectionTest, LassoCancel)
	{
		LassoHarness h;
		auto* s = makeLassoSurface(*this, h);
		Tick();
		ASSERT_NE(s, nullptr);

		InputSequence{}.Down(1.0F, 1.0F).Flush(*s);
		ASSERT_TRUE(h.Lasso.Active());

		h.Lasso.Cancel();
		EXPECT_FALSE(h.Lasso.Active());
	}
}
