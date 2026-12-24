#include "TestSupport.h"
#include "behaviors/Editable.h"
#include "core/Hooks.h"
#include "core/NodeRef.h"
#include "style/StyleEnums.h"
#include "style/StyleSheet.h"
#include "widgets/InputBase.h"
#include <cctype>
#include <string>

namespace mtest
{
	using namespace mocca;
	using namespace mocca::styles;

	using EditableTest = SurfaceTest;

	namespace
	{
		struct Fixture
		{
			NodeRef Host;
			std::string LastValue;
			int Changes = 0;
			behaviors::input::EditableController Controller;

			auto Props() -> widgets::InputBaseProps
			{
				return {
					.Ref = &Host,
					.Style =
						{
							Width(px(240)),
							Height(px(32)),
						},
					.OnValueChange = [this](const std::string& value) -> void
					{
						LastValue = value;
						++Changes;
					},
					.Controller = Controller,
				};
			}
		};

		auto DrawnText(Surface& surface) -> std::string
		{
			auto cmds = commandsOf(surface);
			const auto* text = firstText(cmds);
			return text != nullptr ? text->Content : std::string{};
		}
	}

	TEST_F(EditableTest, TypesAndBackspaces)
	{
		Fixture fx;

		auto* s = AddSurface(
			{.Width = 400, .Height = 120, .Title = "editable"},
			[&]() -> Element { return widgets::InputBase(fx.Props()); }
		);

		ASSERT_NE(s, nullptr);
		Tick(2);

		fx.Host.Focus(FocusReason::Pointer);
		Tick();
		typeText(*s, "hello");
		Tick(2);

		EXPECT_EQ(fx.Controller.Value(), "hello");
		EXPECT_EQ(fx.LastValue, "hello");
		EXPECT_EQ(DrawnText(*s), "hello");

		pressKey(*s, KeyCode::Backspace);
		Tick(2);
		EXPECT_EQ(fx.Controller.Value(), "hell");
		EXPECT_EQ(DrawnText(*s), "hell");
	}

	TEST_F(EditableTest, ArrowsMoveCaretAndTypingInserts)
	{
		Fixture fx;

		auto* s = AddSurface(
			{.Width = 400, .Height = 120, .Title = "editable-arrows"},
			[&]() -> Element { return widgets::InputBase(fx.Props()); }
		);

		Tick(2);
		fx.Host.Focus(FocusReason::Pointer);
		Tick();
		typeText(*s, "abc");
		Tick(2);

		pressKey(*s, KeyCode::Left);
		pressKey(*s, KeyCode::Left);
		Tick(2);
		typeText(*s, "Z");
		Tick(2);

		EXPECT_EQ(fx.Controller.Value(), "aZbc");
		EXPECT_EQ(fx.Controller.Selection().first, 2U);
	}

	TEST_F(EditableTest, SelectAllThenTypeReplaces)
	{
		Fixture fx;

		auto* s = AddSurface(
			{.Width = 400, .Height = 120, .Title = "editable-replace"},
			[&]() -> Element { return widgets::InputBase(fx.Props()); }
		);

		Tick(2);
		fx.Host.Focus(FocusReason::Pointer);
		Tick();
		typeText(*s, "abc");
		Tick(2);

		pressKey(*s, KeyCode::A, {.Ctrl = true});
		Tick();
		typeText(*s, "Z");
		Tick(2);

		EXPECT_EQ(fx.Controller.Value(), "Z");
	}

	TEST_F(EditableTest, UndoRedo)
	{
		Fixture fx;

		auto* s = AddSurface(
			{.Width = 400, .Height = 120, .Title = "editable-undo"},
			[&]() -> Element { return widgets::InputBase(fx.Props()); }
		);

		Tick(2);
		fx.Host.Focus(FocusReason::Pointer);
		Tick();
		typeText(*s, "abc");
		Tick(2);

		pressKey(*s, KeyCode::Z, {.Ctrl = true});
		Tick(2);
		EXPECT_EQ(fx.Controller.Value(), "");

		pressKey(*s, KeyCode::Y, {.Ctrl = true});
		Tick(2);
		EXPECT_EQ(fx.Controller.Value(), "abc");
	}

	TEST_F(EditableTest, ControlledValueIsTruth)
	{
		Fixture fx;
		std::string value = "fixed";

		auto* s = AddSurface(
			{.Width = 400, .Height = 120, .Title = "editable-controlled"},
			[&]() -> Element
			{
				auto props = fx.Props();
				props.Value = value;
				return widgets::InputBase(props);
			}
		);

		Tick(2);
		EXPECT_EQ(DrawnText(*s), "fixed");

		fx.Host.Focus(FocusReason::Pointer);
		Tick();
		typeText(*s, "x");
		Tick(2);

		EXPECT_EQ(fx.LastValue, "fixedx");
		EXPECT_EQ(DrawnText(*s), "fixed");
	}

	TEST_F(EditableTest, BeforeInputCanCancelEdit)
	{
		Fixture fx;
		bool reject = true;
		int before = 0;

		auto* s = AddSurface(
			{.Width = 400, .Height = 120, .Title = "editable-veto"},
			[&]() -> Element
			{
				auto props = fx.Props();
				props.Events = {
					on(behaviors::input::events::BeforeInput,
					   [&](behaviors::input::BeforeInputEvent& ev) -> void
					   {
						   ++before;
						   if (reject)
						   {
							   ev.Details.Cancel();
						   }
					   })
				};
				return widgets::InputBase(props);
			}
		);

		Tick(2);
		fx.Host.Focus(FocusReason::Pointer);
		Tick();

		typeText(*s, "abc");
		Tick(2);
		EXPECT_EQ(fx.Controller.Value(), "");
		EXPECT_EQ(before, 3);
		EXPECT_EQ(fx.Changes, 0);

		reject = false;
		s->MarkDirty();
		Tick(2);
		typeText(*s, "abc");
		Tick(2);
		EXPECT_EQ(fx.Controller.Value(), "abc");
	}

	TEST_F(EditableTest, BeforeInputCanRewriteDataAsMask)
	{
		Fixture fx;

		auto* s = AddSurface(
			{.Width = 400, .Height = 120, .Title = "editable-mask"},
			[&]() -> Element
			{
				auto props = fx.Props();
				props.Events = {
					on(behaviors::input::events::BeforeInput,
					   [](behaviors::input::BeforeInputEvent& ev) -> void
					   {
						   if (!ev.Data.has_value())
						   {
							   return;
						   }
						   auto digits = std::string{};
						   for (char c : *ev.Data)
						   {
							   if (c >= '0' && c <= '9')
							   {
								   digits.push_back(c);
							   }
						   }
						   ev.Data = digits;
					   })
				};
				return widgets::InputBase(props);
			}
		);

		Tick(2);
		fx.Host.Focus(FocusReason::Pointer);
		Tick();

		typeText(*s, "4a2b1");
		Tick(2);

		EXPECT_EQ(fx.Controller.Value(), "421");
	}

	TEST_F(EditableTest, ReadOnlyRefusesEditsButKeepsSelection)
	{
		Fixture fx;

		auto* s = AddSurface(
			{.Width = 400, .Height = 120, .Title = "editable-readonly"},
			[&]() -> Element
			{
				auto props = fx.Props();
				props.ReadOnly = true;
				props.DefaultValue = "hello";
				return widgets::InputBase(props);
			}
		);

		Tick(2);
		fx.Host.Focus(FocusReason::Pointer);
		Tick();

		pressKey(*s, KeyCode::Backspace);
		typeText(*s, "X");
		Tick(2);

		EXPECT_EQ(fx.Controller.Value(), "hello");

		pressKey(*s, KeyCode::A, {.Ctrl = true});
		Tick();
		EXPECT_EQ(fx.Controller.Selection().first, 0U);
		EXPECT_EQ(fx.Controller.Selection().second, 5U);
	}

	TEST_F(EditableTest, DisabledNotFocusable)
	{
		Fixture fx;

		auto* s = AddSurface(
			{.Width = 400, .Height = 120, .Title = "editable-disabled"},
			[&]() -> Element
			{
				auto props = fx.Props();
				props.Disabled = true;
				props.DefaultValue = "hello";
				return widgets::InputBase(props);
			}
		);

		Tick(2);
		fx.Host.Focus(FocusReason::Pointer);
		Tick();
		EXPECT_FALSE(fx.Host.IsFocused());

		typeText(*s, "X");
		Tick(2);
		EXPECT_EQ(fx.Controller.Value(), "hello");
	}

	TEST_F(EditableTest, PasswordRendersBulletsAndKeepsValue)
	{
		Fixture fx;

		auto* s = AddSurface(
			{.Width = 400, .Height = 120, .Title = "editable-password"},
			[&]() -> Element
			{
				auto props = fx.Props();
				props.Obscure = mocca::mtext::ObscureMode::Password;
				return widgets::InputBase(props);
			}
		);

		Tick(2);
		fx.Host.Focus(FocusReason::Pointer);
		Tick();
		typeText(*s, "secret");
		Tick(2);

		EXPECT_EQ(fx.Controller.Value(), "secret");
		EXPECT_EQ(
			DrawnText(*s),
			"\xE2\x80\xA2\xE2\x80\xA2\xE2\x80\xA2\xE2\x80\xA2\xE2\x80\xA2\xE2"
			"\x80\xA2"
		);
	}

	TEST_F(EditableTest, SelectionPaintedBehindText)
	{
		Fixture fx;

		auto* s = AddSurface(
			{.Width = 400, .Height = 120, .Title = "editable-selection"},
			[&]() -> Element
			{
				auto sheet = useStyleSheet({
					{
						.Selector = "InputBase ::part(selection)",
						.Declarations = {styles::BackgroundColor(colors::Blue)},
					},
				});
				auto props = fx.Props();
				props.DefaultValue = "hello";
				props.Sheet = sheet;
				return widgets::InputBase(props);
			}
		);

		Tick(2);
		fx.Host.Focus(FocusReason::Pointer);
		Tick();
		pressKey(*s, KeyCode::Home);
		pressKey(*s, KeyCode::Right, {.Shift = true});
		pressKey(*s, KeyCode::Right, {.Shift = true});
		Tick(2);

		auto cmds = commandsOf(*s);
		EXPECT_TRUE(rectHasColor(cmds, colors::Blue));
	}

	TEST_F(EditableTest, ReportsItselfAsTextInput)
	{
		Fixture fx;

		auto* s = AddSurface(
			{.Width = 400, .Height = 120, .Title = "editable-a11y"},
			[&]() -> Element
			{
				auto props = fx.Props();
				props.DefaultValue = "hi";
				return widgets::InputBase(props);
			}
		);

		Tick(2);
		fx.Host.Focus(FocusReason::Keyboard);
		Tick(2);

		EXPECT_TRUE(s->IsTextInputFocused());
	}

	TEST_F(EditableTest, ControlledRewriteKeepsCaretInPlace)
	{
		Fixture fx;
		std::string value = "abc";

		auto* s = AddSurface(
			{.Width = 400, .Height = 120, .Title = "editable-transform"},
			[&]() -> Element
			{
				auto props = fx.Props();
				props.Value = value;
				props.OnValueChange = [&](const std::string& next) -> void
				{
					std::string upper;
					for (char c : next)
					{
						upper.push_back(
							static_cast<char>(
								std::toupper(static_cast<unsigned char>(c))
							)
						);
					}
					value = upper;
				};
				return widgets::InputBase(props);
			}
		);

		Tick(2);
		fx.Host.Focus(FocusReason::Pointer);
		Tick();

		pressKey(*s, KeyCode::Home);
		pressKey(*s, KeyCode::Right);
		pressKey(*s, KeyCode::Right);
		Tick(2);

		typeText(*s, "x");
		Tick(2);

		EXPECT_EQ(fx.Controller.Value(), "ABXC");
		EXPECT_EQ(fx.Controller.Selection(), std::make_pair(3U, 3U));
	}

	TEST_F(EditableTest, TypingAtEdgeScrollsCaretIntoView)
	{
		Fixture fx;

		auto* s = AddSurface(
			{.Width = 400, .Height = 120, .Title = "editable-scroll"},
			[&]() -> Element
			{
				auto props = fx.Props();
				props.Style = {Width(px(48)), Height(px(24))};
				return widgets::InputBase(props);
			}
		);

		Tick(2);
		fx.Host.Focus(FocusReason::Pointer);
		Tick();

		typeText(*s, "abcdefghijklmnopqrstuvwxyz");
		Tick(4);

		EXPECT_EQ(fx.Controller.Value(), "abcdefghijklmnopqrstuvwxyz");
		ASSERT_GT(fx.Host.ScrollExtent().X, 0.0F);
		EXPECT_GT(fx.Host.ScrollOffset().X, 0.0F);
	}

	TEST_F(EditableTest, OverflowingCaret)
	{
		Fixture fx;

		auto* s = AddSurface(
			{.Width = 400, .Height = 120, .Title = "editable-scroll-padding"},
			[&]() -> Element
			{
				auto props = fx.Props();
				props.Style = {
					Width(px(48)),
					Height(px(24)),
					Border(px(1)),
					Padding(px(2)),
				};
				return widgets::InputBase(props);
			}
		);

		Tick(2);
		fx.Host.Focus(FocusReason::Pointer);
		Tick();

		typeText(*s, "abcdefghijklmnopqrstuvwxyz");
		Tick(4);

		auto caret = fx.Controller.CaretRect();
		auto box = fx.Host.Rect();

		EXPECT_GT(caret.X, box.X + 3.0F);
		EXPECT_LE(caret.X + caret.Width, box.X + box.Width - 1.0F);
	}

	TEST_F(EditableTest, TypingWideDoesntDropCaretOnBorder)
	{
		Fixture fx;

		auto* s = AddSurface(
			{.Width = 400, .Height = 120, .Title = "editable-wide-scroll"},
			[&]() -> Element
			{
				auto props = fx.Props();
				props.Style = {
					Width(px(48)),
					Height(px(24)),
					Border(px(1)),
					Padding(px(2)),
				};
				return widgets::InputBase(props);
			}
		);

		Tick(2);
		fx.Host.Focus(FocusReason::Pointer);
		Tick();

		auto box = fx.Host.Rect();

		for (int n = 1; n <= 24; ++n)
		{
			typeText(*s, "W");
			Tick(3);

			auto caret = fx.Controller.CaretRect();
			EXPECT_GE(caret.X, box.X + 3.0F) << "at " << n;
			EXPECT_LE(caret.X + caret.Width, box.X + box.Width - 1.0F)
				<< "at " << n;
		}
	}

	TEST_F(EditableTest, AnnouncesItselfAsTextInput)
	{
		Fixture fx;

		auto* s = AddSurface(
			{.Width = 400, .Height = 120, .Title = "editable-role"},
			[&]() -> Element
			{
				auto props = fx.Props();
				props.Placeholder = "username";
				return widgets::InputBase(props);
			}
		);

		Tick(2);

		auto snapshot = snapshotOf(*s);
		const auto* input = findRole(*snapshot, aria::Role::TextInput);

		ASSERT_NE(input, nullptr);
		ASSERT_NE(input->Props, nullptr);
		EXPECT_EQ(input->Props->Placeholder, "username");
	}

	TEST_F(EditableTest, PropSheetStylesCaretPart)
	{
		Fixture fx;

		auto* s = AddSurface(
			{.Width = 400, .Height = 120, .Title = "inputbase-sheet"},
			[&]() -> Element
			{
				auto sheet = useStyleSheet({
					{
						.Selector = "::part(caret)",
						.Declarations = {BackgroundColor(colors::Red)},
					},
				});

				auto props = fx.Props();
				props.DefaultValue = "hi";
				props.Sheet = sheet;
				return widgets::InputBase(props);
			}
		);

		Tick(2);
		fx.Host.Focus(FocusReason::Pointer);
		Tick(2);

		EXPECT_TRUE(rectHasColor(commandsOf(*s), colors::Red));
	}

	TEST_F(EditableTest, CaretRectTracksModelOffset)
	{
		Fixture fx;

		AddSurface(
			{.Width = 400, .Height = 120, .Title = "editable-caret"},
			[&]() -> Element
			{
				auto props = fx.Props();
				props.DefaultValue = "hello";
				return widgets::InputBase(props);
			}
		);

		Tick(2);

		auto start = fx.Controller.CaretRectAt(0);
		auto end = fx.Controller.CaretRectAt(5);

		EXPECT_LT(start.X, end.X);
		EXPECT_NEAR(start.Y, end.Y, 1.0F);
	}
}
