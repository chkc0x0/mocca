#include "TestSupport.h"
#include "core/NodeRef.h"
#include "style/StyleEnums.h"

namespace mtest
{
	using namespace mocca;
	using namespace mocca::styles;

	using TextInputPolicyTest = SurfaceTest;

	TEST_F(TextInputPolicyTest, TextInputRoleTurnsCompositionOn)
	{
		NodeRef field;
		NodeRef button;

		auto* s = AddSurface(
			{
				.Width = 300,
				.Height = 200,
				.Title = "text-input-policy",
			},
			[&]() -> Element
			{
				return box(
					BoxDescriptor{
						.Style =
							{
								Width(px(300)),
								Height(px(200)),
								FlexDirection(FlexDirections::Column),
							},
						.Children = {
							box(BoxDescriptor{
								.A11y = a11y(aria::Role::TextInput),
								.Style =
									{
										Width(px(200)),
										Height(px(30)),
									},
								.Ref = &field,
								.Focus = FocusMode::Tab,
							}),
							box(BoxDescriptor{
								.A11y = a11y(aria::Role::Button),
								.Style =
									{
										Width(px(200)),
										Height(px(30)),
									},
								.Ref = &button,
								.Focus = FocusMode::Tab,
							}),
						},
					}
				);
			}
		);

		ASSERT_NE(s, nullptr);
		Tick(2);

		EXPECT_FALSE(s->IsTextInputFocused());

		field.Focus(FocusReason::Pointer);
		Tick();
		EXPECT_TRUE(s->IsTextInputFocused());

		button.Focus(FocusReason::Keyboard);
		Tick();
		EXPECT_FALSE(s->IsTextInputFocused());

		field.Focus(FocusReason::Keyboard);
		Tick();
		EXPECT_TRUE(s->IsTextInputFocused());

		s->ClearFocus(FocusReason::Programmatic);
		Tick();
		EXPECT_FALSE(s->IsTextInputFocused());
	}

	TEST_F(TextInputPolicyTest, TextInputHandlerEnoughWithoutRole)
	{
		NodeRef editor;
		int commits = 0;

		auto* s = AddSurface(
			{
				.Width = 300,
				.Height = 100,
				.Title = "text-input-handler",
			},
			[&]() -> Element
			{
				return box(
					BoxDescriptor{
						.Style = {Width(px(200)), Height(px(30))},
						.Events =
							{
								on(events::TextInput,
								   [&](TextEvent&) -> void { ++commits; }),
							},
						.Ref = &editor,
						.Focus = FocusMode::Tab,
					}
				);
			}
		);

		ASSERT_NE(s, nullptr);
		Tick(2);

		editor.Focus(FocusReason::Keyboard);
		Tick();
		EXPECT_TRUE(s->IsTextInputFocused());

		TextEvent ev{
			.EventType = TextEvent::Type::Preedit,
			.Text = "ni",
		};
		s->RouteText(ev);
		EXPECT_EQ(commits, 1);
	}

	TEST_F(TextInputPolicyTest, FocusReasonReachesFocusedNode)
	{
		NodeRef field;
		bool sawKeyboard = false;
		bool sawPointer = false;

		auto* s = AddSurface(
			{
				.Width = 300,
				.Height = 100,
				.Title = "focus-reason",
			},
			[&]() -> Element
			{
				return box(
					BoxDescriptor{
						.A11y = a11y(aria::Role::TextInput),
						.Style =
							{
								Width(px(200)),
								Height(px(30)),
							},
						.Events =
							{
								on(events::Focus,
								   [&](FocusEvent& ev) -> void
								   {
									   sawKeyboard = ev.Reason ==
													 FocusReason::Keyboard;
									   sawPointer = ev.Reason ==
													FocusReason::Pointer;
								   }),
							},
						.Ref = &field,
						.Focus = FocusMode::Tab,
					}
				);
			}
		);

		ASSERT_NE(s, nullptr);
		Tick(2);

		field.Focus(FocusReason::Keyboard);
		Tick();
		EXPECT_TRUE(sawKeyboard);
		EXPECT_FALSE(sawPointer);

		s->ClearFocus(FocusReason::Programmatic);
		Tick();
		field.Focus(FocusReason::Pointer);
		Tick();
		EXPECT_TRUE(sawPointer);
		EXPECT_FALSE(sawKeyboard);
	}
}
