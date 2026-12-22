#include "TestSupport.h"
#include "input/InputTypes.h"
#include "text/TextKeymap.h"

namespace mtest
{
	using mocca::KeyCode;
	using mocca::KeyEvent;
	using mocca::Modifiers;
	using mocca::PrimaryModifier;
	using mocca::mtext::CaretMove;
	using mocca::mtext::EditAction;
	using mocca::mtext::EditCommand;

	class TextKeymapTest : public AppTest
	{
	public:
		TextKeymapTest() : AppTest("mocca.test.keymap")
		{
		}
	};

	auto press(
		KeyCode code,
		Modifiers mods = {},
		KeyEvent::Type type = KeyEvent::Type::Down
	) -> KeyEvent
	{
		return KeyEvent{
			.EventType = type,
			.Code = code,
			.Mods = mods,
		};
	}

	auto resolve(
		KeyCode code,
		Modifiers mods = {},
		bool multiline = false,
		PrimaryModifier primary = PrimaryModifier::Ctrl
	) -> EditAction
	{
		return EditAction::ResolveEditKey(
			press(code, mods),
			multiline,
			primary
		);
	}

	TEST_F(TextKeymapTest, PlainArrow)
	{
		auto action = resolve(KeyCode::Left);
		EXPECT_EQ(action.Command, EditCommand::Move);
		EXPECT_EQ(action.Move, CaretMove::GraphemeLeft);
		EXPECT_FALSE(action.Extend);
	}

	TEST_F(TextKeymapTest, ShiftExtends)
	{
		auto action = resolve(KeyCode::Right, {.Shift = true});
		EXPECT_EQ(action.Command, EditCommand::Move);
		EXPECT_TRUE(action.Extend);
	}

	TEST_F(TextKeymapTest, CtrlArrowIsWordMove)
	{
		EXPECT_EQ(
			resolve(KeyCode::Left, {.Ctrl = true}).Move,
			CaretMove::WordLeft
		);
		EXPECT_EQ(
			resolve(KeyCode::Right, {.Ctrl = true}).Move,
			CaretMove::WordRight
		);
	}

	TEST_F(TextKeymapTest, MetaNotCommandOnCtrlPlatform)
	{
		EXPECT_EQ(
			resolve(KeyCode::Left, {.Meta = true}).Move,
			CaretMove::GraphemeLeft
		);
		EXPECT_EQ(
			resolve(KeyCode::C, {.Meta = true}).Command,
			EditCommand::None
		);
	}

	TEST_F(TextKeymapTest, MetaCommandOnMac)
	{
		auto meta = PrimaryModifier::Meta;
		EXPECT_EQ(
			resolve(KeyCode::C, {.Meta = true}, false, meta).Command,
			EditCommand::Copy
		);
		EXPECT_EQ(
			resolve(KeyCode::Backspace, {.Meta = true}, false, meta).Command,
			EditCommand::DeleteWordBackward
		);
		EXPECT_EQ(
			resolve(KeyCode::C, {.Ctrl = true}, false, meta).Command,
			EditCommand::None
		);
	}

	TEST_F(TextKeymapTest, Clipboard)
	{
		EXPECT_EQ(
			resolve(KeyCode::A, {.Ctrl = true}).Command,
			EditCommand::SelectAll
		);
		EXPECT_EQ(
			resolve(KeyCode::C, {.Ctrl = true}).Command,
			EditCommand::Copy
		);
		EXPECT_EQ(
			resolve(KeyCode::X, {.Ctrl = true}).Command,
			EditCommand::Cut
		);
		EXPECT_EQ(
			resolve(KeyCode::V, {.Ctrl = true}).Command,
			EditCommand::Paste
		);
	}

	TEST_F(TextKeymapTest, InsertDoesCopyAndPaste)
	{
		EXPECT_EQ(
			resolve(KeyCode::Insert, {.Ctrl = true}).Command,
			EditCommand::Copy
		);
		EXPECT_EQ(
			resolve(KeyCode::Insert, {.Shift = true}).Command,
			EditCommand::Paste
		);
	}

	TEST_F(TextKeymapTest, UndoRedo)
	{
		EXPECT_EQ(
			resolve(KeyCode::Z, {.Ctrl = true}).Command,
			EditCommand::Undo
		);
		EXPECT_EQ(
			resolve(KeyCode::Z, {.Shift = true, .Ctrl = true}).Command,
			EditCommand::Redo
		);
		EXPECT_EQ(
			resolve(KeyCode::Y, {.Ctrl = true}).Command,
			EditCommand::Redo
		);
	}

	TEST_F(TextKeymapTest, EnterSubmitsOrBreaksALine)
	{
		EXPECT_EQ(resolve(KeyCode::Enter).Command, EditCommand::Submit);
		EXPECT_EQ(
			resolve(KeyCode::Enter, {}, true).Command,
			EditCommand::InsertNewline
		);
	}

	TEST_F(TextKeymapTest, ShiftDeleteCuts)
	{
		EXPECT_EQ(
			resolve(KeyCode::Delete, {.Shift = true}).Command,
			EditCommand::Cut
		);
	}

	TEST_F(TextKeymapTest, TabNeverConsumed)
	{
		EXPECT_EQ(resolve(KeyCode::Tab).Command, EditCommand::None);
		EXPECT_EQ(
			resolve(KeyCode::Tab, {.Shift = true}).Command,
			EditCommand::None
		);
	}

	TEST_F(TextKeymapTest, KeyUpResolvesToNothing)
	{
		auto action = EditAction::ResolveEditKey(
			press(KeyCode::Backspace, {}, KeyEvent::Type::Up),
			false,
			PrimaryModifier::Ctrl
		);

		EXPECT_EQ(action.Command, EditCommand::None);
	}
}
