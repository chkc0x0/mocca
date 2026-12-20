#include "TestSupport.h"
#include "core/Hooks.h"

namespace mtest
{
	using namespace mocca::styles;
	using HarnessTest = SurfaceTest;

	TEST_F(HarnessTest, FakeClockDrivesTicks)
	{
		double observed = -1.0;

		auto* s = AddSurface(
			{.Width = 100, .Height = 100, .Title = "clock"},
			[&]() -> mocca::Element
			{
				observed = mocca::useContext()->TimeMs();
				return box(10, 10);
			}
		);

		SetFrameMs(25.0);

		Step();
		EXPECT_DOUBLE_EQ(NowMs(), 25.0);
		EXPECT_DOUBLE_EQ(observed, 25.0);

		s->MarkDirty();
		Step();
		EXPECT_DOUBLE_EQ(NowMs(), 50.0);
		EXPECT_DOUBLE_EQ(observed, 50.0);

		AdvanceMs(250.0);
		EXPECT_DOUBLE_EQ(NowMs(), 300.0);
	}

	TEST_F(HarnessTest, PointerClickAndCapture)
	{
		mocca::NodeRef* inner = nullptr;
		int downs = 0;
		int ups = 0;
		int moves = 0;

		auto* s = AddSurface(
			{.Width = 200, .Height = 200, .Title = "pointer"},
			[&]() -> mocca::Element
			{
				inner = mocca::useNode();
				return mocca::box(
					mocca::BoxDescriptor{
						.Style = {Width(px(200)), Height(px(200))},
						.Children = {
							mocca::box(
								mocca::BoxDescriptor{
									.Style = {Width(px(100)), Height(px(100))},
									.Events =
										{
											mocca::on(
												mocca::events::PointerDown,
												[&](mocca::PointerEvent&) -> void
												{ downs++; }
											),
											mocca::on(
												mocca::events::PointerUp,
												[&](mocca::PointerEvent&) -> void
												{ ups++; }
											),
											mocca::on(
												mocca::events::PointerMove,
												[&](mocca::PointerEvent&) -> void
												{ moves++; }
											),
										},
									.Ref = inner,
								}
							),
						},
					}
				);
			}
		);

		Tick();
		ASSERT_NE(inner, nullptr);
		ASSERT_TRUE(inner->Valid());

		click(*s, 10.0F, 10.0F);
		EXPECT_EQ(downs, 1);
		EXPECT_EQ(ups, 1);

		InputSequence{}.Down(10.0F, 10.0F).Flush(*s);
		s->CapturePointer(inner->Id());

		InputSequence{}.Move(180.0F, 180.0F).Flush(*s);
		InputSequence{}.Up(180.0F, 180.0F).Flush(*s);

		EXPECT_EQ(downs, 2);
		EXPECT_EQ(ups, 2);
		EXPECT_EQ(moves, 1);
	}

	TEST_F(HarnessTest, KeyboardAndTextBatches)
	{
		mocca::NodeRef* field = nullptr;
		std::vector<mocca::KeyCode> keys;
		std::string text;

		auto* s = AddSurface(
			{.Width = 100, .Height = 100, .Title = "keys"},
			[&]() -> mocca::Element
			{
				field = mocca::useNode();
				return mocca::box(
					mocca::BoxDescriptor{
						.Style = {Width(px(100)), Height(px(100))},
						.Children = {
							mocca::box(
								mocca::BoxDescriptor{
									.Style = {Width(px(100)), Height(px(50))},
									.Events =
										{
											mocca::on(
												mocca::events::KeyDown,
												[&](mocca::KeyEvent& ev) -> void
												{ keys.push_back(ev.Code); }
											),
											mocca::on(
												mocca::events::TextInput,
												[&](mocca::TextEvent& ev) -> void
												{
													if (ev.EventType ==
														mocca::TextEvent::Type::
															Commit)
													{
														text += ev.Text;
													}
												}
											),
										},
									.Ref = field,
									.Focus = mocca::FocusMode::Tab,
								}
							),
						},
					}
				);
			}
		);

		Tick();
		ASSERT_NE(field, nullptr);
		ASSERT_TRUE(field->Valid());
		s->FocusNode(field->Id());

		pressKey(*s, mocca::KeyCode::Enter);
		ASSERT_EQ(keys.size(), 1U);
		EXPECT_EQ(keys[0], mocca::KeyCode::Enter);

		typeText(*s, "hello");
		EXPECT_EQ(text, "hello");
		EXPECT_EQ(s->GetLastInputSource(), mocca::InputSource::Text);

		InputSequence{}.Text("!").Preedit("x", 0, 1).Flush(*s);
		EXPECT_EQ(text, "hello!");
	}

	TEST_F(HarnessTest, ChildSurfaceHelper)
	{
		int childRenders = 0;

		auto* parent = AddSurface(
			{.Width = 200, .Height = 200, .Title = "parent"},
			[]() -> mocca::Element { return box(200, 200); }
		);

		auto* child = AddChildSurface(
			parent,
			{.Width = 50, .Height = 50, .X = 20, .Y = 30, .Title = "child"},
			[&]() -> mocca::Element
			{
				childRenders++;
				return box(50, 50);
			}
		);

		ASSERT_NE(child, nullptr);
		EXPECT_EQ(child->GetParent(), parent);
		EXPECT_FLOAT_EQ(child->GetFrame().X, 20.0F);
		EXPECT_FLOAT_EQ(child->GetFrame().Y, 30.0F);

		Tick();
		EXPECT_GE(childRenders, 1);
	}

	TEST_F(HarnessTest, A11ySnapshotAssertions)
	{
		auto* s = AddSurface(
			{.Width = 100, .Height = 100, .Title = "a11y"},
			[]() -> mocca::Element
			{
				return mocca::box(
					mocca::BoxDescriptor{
						.Style = {Width(px(100)), Height(px(100))},
						.Children = {
							mocca::box(
								mocca::BoxDescriptor{
									.A11y = mocca::a11y({
										.Role = mocca::aria::Role::Button,
										.Id = mocca::aria::id("save"),
										.Name = "Save",
									}),
									.Style = {Width(px(50)), Height(px(20))},
								}
							),
						},
					}
				);
			}
		);

		Tick();

		auto snapshot = snapshotOf(*s);
		ASSERT_NE(snapshot, nullptr);

		EXPECT_A11Y_ROLE(*snapshot, mocca::aria::Role::Window);
		EXPECT_A11Y_ROLE_COUNT(*snapshot, mocca::aria::Role::Button, 1);
		EXPECT_FALSE(hasRole(*snapshot, mocca::aria::Role::ListBox));

		const auto* button = findRole(*snapshot, mocca::aria::Role::Button);
		ASSERT_NE(button, nullptr);
		EXPECT_EQ(button->Name, "Save");
		EXPECT_EQ(findA11yName(*snapshot, "Save"), button);
		EXPECT_EQ(findA11yPropsId(*snapshot, mocca::aria::id("save")), button);
		EXPECT_EQ(findA11yNode(*snapshot, button->Id), button);
		EXPECT_EQ(findAllOfRole(*snapshot, mocca::aria::Role::Button).size(), 1U);
	}

	TEST_F(HarnessTest, ContextProbeTracksInvalidation)
	{
		ContextProbe<int> probe{"harness.count", -1};
		std::function<void(int)> setValue;
		mocca::NodeRef* providerBox = nullptr;
		int siblingRenders = 0;

		auto* parent = AddSurface(
			{.Width = 100, .Height = 100, .Title = "context"},
			[&]() -> mocca::Element
			{
				return mocca::box({
					mocca::component(
						[&]() -> mocca::Element
						{
							auto [value, setState] = mocca::useState(0);
							setValue = [setState](int next) -> void
							{ setState(next); };
							mocca::useContext()->Provide("harness.count", value, -1);

							providerBox = mocca::useNode();
							return mocca::box(
								mocca::BoxDescriptor{
									.Style = {Width(px(20)), Height(px(20))},
									.Ref = providerBox,
								}
							);
						}
					),
					mocca::component(
						[&]() -> mocca::Element
						{
							siblingRenders++;
							return box(10, 10);
						}
					),
				});
			}
		);

		Tick();
		ASSERT_NE(parent, nullptr);
		ASSERT_NE(providerBox, nullptr);
		ASSERT_TRUE(providerBox->Valid());

		(void)AddChildSurface(
			parent,
			{.Width = 50, .Height = 50, .Title = "consumer"},
			[&]() -> mocca::Element
			{
				probe.Read();
				return box(10, 10);
			},
			providerBox->Id()
		);

		Tick();
		ASSERT_TRUE(probe.HasValue());
		EXPECT_EQ(probe.Value(), 0);
		EXPECT_EQ(probe.Renders.Count(), 1);

		int rendersBefore = probe.Renders.Count();
		int siblingBefore = siblingRenders;

		ASSERT_TRUE(setValue);
		setValue(7);
		Tick();

		EXPECT_EQ(probe.Value(), 7);
		EXPECT_EQ(probe.Renders.DeltaSince(rendersBefore), 1);
		EXPECT_EQ(siblingRenders, siblingBefore);
	}
}
