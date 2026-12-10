#include "../TestSupport.h"
#include "behaviors/Focus.h"
#include "core/Hooks.h"
#include "core/NodeRef.h"
#include <string>
#include <vector>

namespace mtest
{
	using namespace mocca::behaviors;
	using TypeaheadTest = SurfaceTest;

	struct TypeaheadHarness
	{
		class Typeahead Typeahead;
		mocca::NodeRef* Container = nullptr;
		int Matches = 0;
		std::size_t LastIndex = 0;
		std::string LastText;
	};

	auto makeTypeaheadSurface(
		SurfaceTest& test,
		TypeaheadHarness& out,
		std::vector<TypeaheadItem> items
	) -> mocca::Surface*
	{
		return test.AddSurface(
			{.Width = 200, .Height = 100, .Title = "typeahead"},
			[&out, items = std::move(items)]() -> mocca::Element
			{
				auto [active, setActive] = mocca::useState(-1);
				auto* node = mocca::useNode();
				out.Container = node;

				out.Typeahead = useTypeahead({
					.Items = items,
					.CurrentIndex = active,
					.OnMatch = [&out, setActive](
								   std::size_t index,
								   const TypeaheadItem& item
							   ) -> void
					{
						out.Matches++;
						out.LastIndex = index;
						out.LastText = item.Text;
						setActive(static_cast<int>(index));
					},
				});

				return mocca::box(
					mocca::BoxDescriptor{
						.Style =
							{
								mocca::styles::Width(mocca::styles::px(200)),
								mocca::styles::Height(mocca::styles::px(100)),
							},
						.Events = out.Typeahead.Events(),
						.Ref = node,
						.Focus = mocca::FocusMode::Tab,
					}
				);
			}
		);
	}

	TEST_F(TypeaheadTest, PrefixMatching)
	{
		TypeaheadHarness h;
		auto* s = makeTypeaheadSurface(
			*this,
			h,
			{{.Text = "Apple"}, {.Text = "Apricot"}, {.Text = "Banana"}}
		);
		Tick();

		h.Container->Focus();
		Tick();

		commitText(*s, "a");
		Tick();
		ASSERT_EQ(h.Matches, 1);
		EXPECT_EQ(h.LastIndex, 0U);
		EXPECT_EQ(h.Typeahead.Buffer(), "a");

		commitText(*s, "p");
		Tick();
		ASSERT_EQ(h.Matches, 2);
		EXPECT_EQ(h.LastIndex, 0U);
		EXPECT_EQ(h.Typeahead.Buffer(), "ap");

		commitText(*s, "r");
		Tick();
		EXPECT_EQ(h.LastIndex, 1U);
		EXPECT_EQ(h.Typeahead.Buffer(), "apr");

		commitText(*s, "b");
		Tick();
		EXPECT_EQ(h.LastIndex, 2U);
		EXPECT_EQ(h.Typeahead.Buffer(), "b");
	}

	TEST_F(TypeaheadTest, RepeatedCharacterCycles)
	{
		TypeaheadHarness h;
		auto* s = makeTypeaheadSurface(
			*this,
			h,
			{{.Text = "Apple"}, {.Text = "Apricot"}, {.Text = "Avocado"}}
		);
		Tick();

		h.Container->Focus();
		Tick();

		commitText(*s, "a");
		Tick();
		EXPECT_EQ(h.LastIndex, 0U);

		commitText(*s, "a");
		Tick();
		EXPECT_EQ(h.LastIndex, 1U);

		commitText(*s, "a");
		Tick();
		EXPECT_EQ(h.LastIndex, 2U);

		commitText(*s, "a");
		Tick();
		EXPECT_EQ(h.LastIndex, 0U);
	}

	TEST_F(TypeaheadTest, TimeoutRestartsBuffer)
	{
		TypeaheadHarness h;
		auto* s = makeTypeaheadSurface(
			*this,
			h,
			{{.Text = "Apple"}, {.Text = "Banana"}}
		);
		Tick();

		h.Container->Focus();
		Tick();

		commitText(*s, "a");
		Tick();
		ASSERT_EQ(h.LastIndex, 0U);

		AdvanceMs(600.0);

		commitText(*s, "b");
		Tick();

		EXPECT_EQ(h.LastIndex, 1U);
		EXPECT_EQ(h.Typeahead.Buffer(), "b");
	}

	TEST_F(TypeaheadTest, SkipsDisabledItems)
	{
		TypeaheadHarness h;
		auto* s = makeTypeaheadSurface(
			*this,
			h,
			{{.Text = "Apple", .Disabled = true},
			 {.Text = "Apricot"},
			 {.Text = "Banana"}}
		);
		Tick();

		h.Container->Focus();
		Tick();

		commitText(*s, "a");
		Tick();
		EXPECT_EQ(h.LastIndex, 1U);

		commitText(*s, "b");
		Tick();
		EXPECT_EQ(h.LastIndex, 2U);
	}

	TEST_F(TypeaheadTest, PointerResetsBuffer)
	{
		TypeaheadHarness h;
		auto* s = makeTypeaheadSurface(
			*this,
			h,
			{{.Text = "Apple"}, {.Text = "Apricot"}, {.Text = "Banana"}}
		);
		Tick();

		h.Container->Focus();
		Tick();

		commitText(*s, "a");
		Tick();
		ASSERT_EQ(h.Typeahead.Buffer(), "a");

		click(*s, 10.0F, 10.0F);
		Tick();

		commitText(*s, "b");
		Tick();
		EXPECT_EQ(h.Typeahead.Buffer(), "b");
		EXPECT_EQ(h.LastIndex, 2U);
	}

	TEST_F(TypeaheadTest, PreeditIsIgnored)
	{
		TypeaheadHarness h;
		auto* s = makeTypeaheadSurface(
			*this,
			h,
			{{.Text = "Apple"}, {.Text = "Banana"}}
		);
		Tick();

		h.Container->Focus();
		Tick();

		InputSequence{}.Preedit("ap").Flush(*s);
		Tick();

		EXPECT_EQ(h.Matches, 0);
		EXPECT_EQ(h.Typeahead.Buffer(), "");
	}

	TEST_F(TypeaheadTest, NoMatchKeepsSearchAvailable)
	{
		TypeaheadHarness h;
		auto* s = makeTypeaheadSurface(
			*this,
			h,
			{{.Text = "Apple"}, {.Text = "Banana"}}
		);
		Tick();

		h.Container->Focus();
		Tick();

		commitText(*s, "z");
		Tick();
		EXPECT_EQ(h.Matches, 0);

		commitText(*s, "b");
		Tick();
		EXPECT_EQ(h.LastIndex, 1U);
	}
}
