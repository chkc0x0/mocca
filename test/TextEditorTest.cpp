#include "TestSupport.h"
#include "core/Application.h"
#include "style/StyleEnums.h"
#include "text/EmbeddedFont.h"
#include "text/FontRegistry.h"
#include "text/TextEditor.h"
#include "text/TextGeometry.h"
#include "text/TextLayout.h"
#include "text/TextLayoutBuilder.h"
#include "text/TextShaper.h"
#include "text/Unicode.h"
#include <memory>
#include <string>

namespace mtest
{
	using mocca::mtext::CaretAffinity;
	using mocca::mtext::CaretMove;
	using mocca::mtext::TextEditor;
	using mocca::mtext::TextLayout;
	using mocca::mtext::TextLayoutStyle;
	using mocca::mtext::TextPosition;
	using mocca::mtext::TextSelection;
	using mocca::styles::TextAlignment;

	class TextEditorTest : public AppTest
	{
	public:
		TextEditorTest() : AppTest("mocca.test.editor")
		{
		}

	protected:
		void SetUp() override
		{
			AppTest::SetUp();
			App().Fonts().RegisterMemory(
				mocca::mtext::detail::embeddedInterFont(),
				false,
				mocca::mtext::FontDescriptorOverrides{.Family = "Test"}
			);
		}

		static auto LayoutOf(
			std::string_view text,
			float size = 16.0F,
			float maxWidth = 4096.0F,
			bool wrap = false
		) -> std::shared_ptr<const TextLayout>
		{
			TextLayoutStyle style;
			style.Families = {"Test"};
			style.SizePx = size;

			auto shaped = mocca::mtext::detail::TextShaper::Shape(text, style);
			return mocca::mtext::detail::TextLayoutBuilder::LayoutFor(
				shaped,
				style,
				maxWidth,
				wrap
			);
		}

		static auto PointAt(const TextLayout& layout, std::uint32_t offset)
			-> mocca::Vector2
		{
			auto caret = mocca::mtext::TextGeometry::CaretAt(
				layout,
				{.Offset = offset},
				4096.0F,
				TextAlignment::Start
			);
			return {.X = caret.X + 0.5F, .Y = caret.Y + (caret.Height * 0.5F)};
		}

		static void Move(
			TextEditor& editor,
			CaretMove kind,
			bool extend,
			const TextLayout& layout,
			float boxWidth = 4096.0F
		)
		{
			editor.Move(kind, extend, layout, boxWidth, TextAlignment::Start);
		}

		static void Click(
			TextEditor& editor,
			const TextLayout& layout,
			std::uint32_t offset,
			int count = 1,
			bool shift = false
		)
		{
			mocca::Modifiers mods{.Shift = shift};
			auto point = PointAt(layout, offset);
			editor.PointerDown(
				point,
				mods,
				count,
				layout,
				4096.0F,
				TextAlignment::Start
			);
			editor.PointerUp();
		}

		static auto Selection(std::uint32_t anchor, std::uint32_t active)
			-> TextSelection
		{
			return TextSelection{
				.Anchor = anchor,
				.Active = active,
				.ActiveAffinity = CaretAffinity::Downstream,
			};
		}
	};

	TEST_F(TextEditorTest, StartsEmpty)
	{
		TextEditor editor;

		EXPECT_TRUE(editor.Text().empty());
		EXPECT_EQ(editor.Caret().Offset, 0U);
		EXPECT_TRUE(editor.Selection().IsEmpty());
		EXPECT_TRUE(editor.SelectedText().empty());
		EXPECT_FALSE(editor.CanUndo());
		EXPECT_FALSE(editor.CanRedo());
	}

	TEST_F(TextEditorTest, InsertAtCaretMovesCaretAfterText)
	{
		TextEditor editor;
		editor.InsertText("ab");
		editor.InsertText("cd");

		EXPECT_EQ(editor.Text(), "abcd");
		EXPECT_EQ(editor.Caret().Offset, 4U);
		EXPECT_TRUE(editor.Selection().IsEmpty());
	}

	TEST_F(TextEditorTest, InsertReplacesSelection)
	{
		TextEditor editor;
		editor.SetText("hello world");
		editor.SetSelection(Selection(6, 11));

		editor.InsertText("there");

		EXPECT_EQ(editor.Text(), "hello there");
		EXPECT_EQ(editor.Caret().Offset, 11U);
	}

	TEST_F(TextEditorTest, SingleLineStripsNewlines)
	{
		TextEditor editor;

		editor.SetText("a\nb\r\nc");

		EXPECT_EQ(editor.Text(), "abc");
	}

	TEST_F(TextEditorTest, MultilineKeepsNewlines)
	{
		TextEditor editor;
		editor.Multiline = true;

		editor.SetText("a\nb");

		EXPECT_EQ(editor.Text(), "a\nb");
	}

	TEST_F(TextEditorTest, MaxGraphemesTruncatesInsert)
	{
		TextEditor editor;
		editor.MaxGraphemes = 4;

		editor.InsertText("abcdef");

		EXPECT_EQ(editor.Text(), "abcd");
		EXPECT_EQ(editor.Caret().Offset, 4U);

		editor.InsertText("zz");

		EXPECT_EQ(editor.Text(), "abcd");
	}

	TEST_F(TextEditorTest, MaxGraphemesCountsClustersNotBytes)
	{
		TextEditor editor;
		editor.MaxGraphemes = 2;

		editor.InsertText(
			"\xF0\x9F\x91\xA8\xE2\x80\x8D\xF0\x9F\x91\xA9\xE2\x80\x8D\xF0\x9F"
			"\x91\xA7\xF0\x9F\x91\xA6"
		);
		editor.InsertText("ab");

		EXPECT_EQ(mocca::mtext::Unicode::CountGraphemes(editor.Text()), 2U);
	}

	TEST_F(TextEditorTest, MaxGraphemesLeavesReplacedSelectionRoom)
	{
		TextEditor editor;
		editor.MaxGraphemes = 3;
		editor.SetText("abc");
		editor.SelectAll();

		editor.InsertText("wxyz");

		EXPECT_EQ(editor.Text(), "wxy");
	}

	TEST_F(TextEditorTest, DeleteBackwardRemovesCluster)
	{
		TextEditor editor;
		editor.SetText("ae\xCC\x81");
		editor.SetCaret({.Offset = 4});

		editor.DeleteBackward();

		EXPECT_EQ(editor.Text(), "ae");
	}

	TEST_F(TextEditorTest, DeleteBackwardSelection)
	{
		TextEditor editor;
		editor.SetText("hello");
		editor.SetSelection(Selection(1, 3));

		editor.DeleteBackward();

		EXPECT_EQ(editor.Text(), "hlo");
		EXPECT_EQ(editor.Caret().Offset, 1U);
	}

	TEST_F(TextEditorTest, DeleteWordBackwardTrailingSpace)
	{
		TextEditor editor;
		editor.SetText("foo bar  ");
		editor.SetCaret({.Offset = 9});

		editor.DeleteBackward(true);

		EXPECT_EQ(editor.Text(), "foo ");
	}

	TEST_F(TextEditorTest, DeleteForwardJoinsLines)
	{
		TextEditor editor;
		editor.Multiline = true;
		editor.SetText("a\nb");
		editor.SetCaret({.Offset = 1});

		editor.DeleteForward();

		EXPECT_EQ(editor.Text(), "ab");
	}

	TEST_F(TextEditorTest, ReadOnlyRejectsEditsButAllowsSelection)
	{
		TextEditor editor;
		editor.ReadOnly = true;
		editor.SetText("hello");

		editor.InsertText("x");
		editor.SetSelection(Selection(0, 5));
		editor.DeleteBackward();
		editor.DeleteForward();

		EXPECT_EQ(editor.Text(), "hello");
		EXPECT_EQ(editor.SelectedText(), "hello");
	}

	TEST_F(TextEditorTest, SelectAll)
	{
		TextEditor editor;
		editor.SetText("abc");
		editor.SelectAll();

		EXPECT_EQ(editor.Selection().Start(), 0U);
		EXPECT_EQ(editor.Selection().End(), 3U);
		EXPECT_EQ(editor.SelectedText(), "abc");
	}

	TEST_F(TextEditorTest, TypingBurstOneUndoEntry)
	{
		TextEditor editor;
		editor.InsertText("a");
		editor.InsertText("b");
		editor.InsertText("c");

		ASSERT_TRUE(editor.CanUndo());
		editor.Undo();

		EXPECT_EQ(editor.Text(), "");
		EXPECT_FALSE(editor.CanUndo());
	}

	TEST_F(TextEditorTest, BreakingCoalescingStartsANewEntry)
	{
		TextEditor editor;
		editor.InsertText("ab");
		editor.BreakUndoCoalescing();
		editor.InsertText("cd");

		editor.Undo();
		EXPECT_EQ(editor.Text(), "ab");

		editor.Undo();
		EXPECT_EQ(editor.Text(), "");
	}

	TEST_F(TextEditorTest, UndoRestoresSelectionAndCaret)
	{
		TextEditor editor;
		editor.SetText("hello world");
		editor.SetSelection(Selection(0, 5));
		editor.InsertText("bye");

		ASSERT_EQ(editor.Text(), "bye world");

		editor.Undo();

		EXPECT_EQ(editor.Text(), "hello world");
		EXPECT_EQ(editor.Selection().Start(), 0U);
		EXPECT_EQ(editor.Selection().End(), 5U);
	}

	TEST_F(TextEditorTest, RedoDroppedByNewEdit)
	{
		TextEditor editor;
		editor.InsertText("ab");
		editor.Undo();
		ASSERT_TRUE(editor.CanRedo());

		editor.InsertText("z");

		EXPECT_FALSE(editor.CanRedo());
		EXPECT_EQ(editor.Text(), "z");
	}

	TEST_F(TextEditorTest, UndoRedoRoundTrips)
	{
		TextEditor editor;
		editor.InsertText("one");
		editor.BreakUndoCoalescing();
		editor.InsertText("two");

		editor.Undo();
		EXPECT_EQ(editor.Text(), "one");

		editor.Redo();
		EXPECT_EQ(editor.Text(), "onetwo");
	}

	TEST_F(TextEditorTest, ArrowWithSelectionCollapsesToEdge)
	{
		auto layout = LayoutOf("hello");
		TextEditor editor;
		editor.SetText("hello");
		editor.SetSelection(Selection(1, 4));

		Move(editor, CaretMove::GraphemeRight, false, *layout);
		EXPECT_EQ(editor.Caret().Offset, 4U);

		editor.SetSelection(Selection(1, 4));
		Move(editor, CaretMove::GraphemeLeft, false, *layout);
		EXPECT_EQ(editor.Caret().Offset, 1U);

		EXPECT_TRUE(editor.Selection().IsEmpty());
	}

	TEST_F(TextEditorTest, ShiftArrowExtendsAndKeepsAnchor)
	{
		auto layout = LayoutOf("hello");
		TextEditor editor;
		editor.SetText("hello");
		editor.SetCaret({.Offset = 1});

		Move(editor, CaretMove::GraphemeRight, true, *layout);
		Move(editor, CaretMove::GraphemeRight, true, *layout);

		EXPECT_EQ(editor.Selection().Anchor, 1U);
		EXPECT_EQ(editor.Selection().Active, 3U);
		EXPECT_EQ(editor.SelectedText(), "el");

		Move(editor, CaretMove::GraphemeLeft, true, *layout);
		EXPECT_EQ(editor.Selection().Active, 2U);
		EXPECT_EQ(editor.Selection().Anchor, 1U);
	}

	TEST_F(TextEditorTest, WordMoveCrossesSpace)
	{
		auto layout = LayoutOf("foo bar");
		TextEditor editor;
		editor.SetText("foo bar");
		editor.SetCaret({.Offset = 7});

		Move(editor, CaretMove::WordLeft, false, *layout);
		EXPECT_EQ(editor.Caret().Offset, 4U);

		Move(editor, CaretMove::WordLeft, false, *layout);
		EXPECT_EQ(editor.Caret().Offset, 0U);

		Move(editor, CaretMove::WordRight, false, *layout);
		EXPECT_EQ(editor.Caret().Offset, 3U);
	}

	TEST_F(TextEditorTest, DocStartEnd)
	{
		auto layout = LayoutOf("hello world");
		TextEditor editor;
		editor.SetText("hello world");
		editor.SetCaret({.Offset = 5});

		Move(editor, CaretMove::DocEnd, false, *layout);
		EXPECT_EQ(editor.Caret().Offset, 11U);

		Move(editor, CaretMove::DocStart, false, *layout);
		EXPECT_EQ(editor.Caret().Offset, 0U);
	}

	TEST_F(TextEditorTest, LineStartEndOnSingleLine)
	{
		auto layout = LayoutOf("hello world");
		TextEditor editor;
		editor.SetText("hello world");
		editor.SetCaret({.Offset = 5});

		Move(editor, CaretMove::LineEnd, false, *layout);
		EXPECT_EQ(editor.Caret().Offset, 11U);

		Move(editor, CaretMove::LineStart, false, *layout);
		EXPECT_EQ(editor.Caret().Offset, 0U);
	}

	TEST_F(TextEditorTest, DoubleClickSelectsWord)
	{
		auto layout = LayoutOf("foo bar baz");
		TextEditor editor;
		editor.SetText("foo bar baz");

		Click(editor, *layout, 5, 2);

		EXPECT_EQ(editor.SelectedText(), "bar");
		EXPECT_EQ(editor.Selection().Start(), 4U);
		EXPECT_EQ(editor.Selection().End(), 7U);
	}

	TEST_F(TextEditorTest, TripleClickSelectsWholeLine)
	{
		auto layout = LayoutOf("foo bar");
		TextEditor editor;
		editor.SetText("foo bar");

		Click(editor, *layout, 2, 3);

		EXPECT_EQ(editor.SelectedText(), "foo bar");
	}

	TEST_F(TextEditorTest, ShiftClickExtendsFromCaret)
	{
		auto layout = LayoutOf("hello");
		TextEditor editor;
		editor.SetText("hello");
		editor.SetCaret({.Offset = 1});

		Click(editor, *layout, 4, 1, true);

		EXPECT_EQ(editor.Selection().Anchor, 1U);
		EXPECT_EQ(editor.Selection().Active, 4U);
		EXPECT_EQ(editor.SelectedText(), "ell");
	}

	TEST_F(TextEditorTest, DragExtendsSelection)
	{
		auto layout = LayoutOf("hello");
		TextEditor editor;
		editor.SetText("hello");

		auto from = PointAt(*layout, 1);
		editor.PointerDown(from, {}, 1, *layout, 4096.0F, TextAlignment::Start);

		auto to = PointAt(*layout, 4);
		editor.PointerDrag(to, *layout, 4096.0F, TextAlignment::Start);
		editor.PointerUp();

		EXPECT_EQ(editor.SelectedText(), "ell");
	}

	TEST_F(TextEditorTest, DoubleClickDragExtendsByWord)
	{
		auto layout = LayoutOf("foo bar baz");
		TextEditor editor;
		editor.SetText("foo bar baz");

		Click(editor, *layout, 5, 2);
		editor.PointerDown(
			PointAt(*layout, 5),
			{},
			2,
			*layout,
			4096.0F,
			TextAlignment::Start
		);
		editor.PointerDrag(
			PointAt(*layout, 9),
			*layout,
			4096.0F,
			TextAlignment::Start
		);

		EXPECT_EQ(editor.SelectedText(), "bar baz");
	}

	TEST_F(TextEditorTest, PreeditShowsInDisplayTextButNotInValue)
	{
		TextEditor editor;
		editor.SetText("ab");
		editor.SetCaret({.Offset = 1});

		editor.SetPreedit("XX", 2, 2);

		ASSERT_TRUE(editor.HasComposition());
		EXPECT_EQ(editor.Text(), "ab");
		EXPECT_EQ(editor.DisplayText(), "aXXb");
		EXPECT_EQ(editor.CaretInDisplay().Offset, 3U);
		EXPECT_EQ(editor.CompositionRange().first, 1U);
		EXPECT_EQ(editor.CompositionRange().second, 3U);
	}

	TEST_F(TextEditorTest, CommitReplacesPreeditInPlace)
	{
		TextEditor editor;
		editor.SetText("ab");
		editor.SetCaret({.Offset = 1});

		editor.SetPreedit("XX", 2, 2);
		editor.CommitText("\xE3\x81\x82");

		EXPECT_FALSE(editor.HasComposition());
		EXPECT_EQ(
			editor.Text(),
			"a\xE3\x81\x82"
			"b"
		);
		EXPECT_EQ(editor.Caret().Offset, 4U);
		EXPECT_EQ(editor.DisplayText(), editor.Text());
	}

	TEST_F(TextEditorTest, CancelPreeditLeavesTextUntouched)
	{
		TextEditor editor;
		editor.SetText("ab");
		editor.SetCaret({.Offset = 1});

		editor.SetPreedit("XX", 1, 1);
		editor.CancelPreedit();

		EXPECT_FALSE(editor.HasComposition());
		EXPECT_EQ(editor.Text(), "ab");
		EXPECT_EQ(editor.Caret().Offset, 1U);
	}

	TEST_F(TextEditorTest, PreeditReplacesSelectionAndCommitDropsIt)
	{
		TextEditor editor;
		editor.SetText("hello");
		editor.SetSelection(Selection(1, 4));

		editor.SetPreedit("Z", 1, 1);
		EXPECT_EQ(editor.DisplayText(), "hZo");

		editor.CommitText("Z");
		EXPECT_EQ(editor.Text(), "hZo");
	}

	TEST_F(TextEditorTest, SetTextKeepsCaretWhenStillFits)
	{
		TextEditor editor;
		editor.SetText("hello");
		editor.SetCaret({.Offset = 5});

		editor.SetText("hello world");

		EXPECT_EQ(editor.Caret().Offset, 5U);

		editor.SetText("hel");
		EXPECT_EQ(editor.Caret().Offset, 3U);
	}

	TEST_F(TextEditorTest, CaretSnapsToGraphemeBoundary)
	{
		TextEditor editor;
		editor.SetText("ae\xCC\x81");
		editor.SetCaret({.Offset = 2});

		EXPECT_EQ(editor.Caret().Offset, 1U);
	}
	TEST_F(TextEditorTest, SoftWrapBoundaryFlipsAffinityBeforeMoving)
	{
		auto content = std::string("hello world again");
		auto layout = LayoutOf(content, 16.0F, 45.0F, true);
		ASSERT_GE(layout->Lines.size(), 2U);

		auto boundary = layout->Lines[0].End;
		ASSERT_GT(boundary, 0U);
		ASSERT_LT(boundary, content.size());

		TextEditor editor;
		editor.SetText(content);
		editor.SetCaret(
			{.Offset = boundary, .Affinity = CaretAffinity::Downstream}
		);

		Move(editor, CaretMove::GraphemeLeft, false, *layout, 45.0F);
		EXPECT_EQ(editor.Caret().Offset, boundary);
		EXPECT_EQ(editor.Caret().Affinity, CaretAffinity::Upstream);

		Move(editor, CaretMove::GraphemeLeft, false, *layout, 45.0F);
		EXPECT_LT(editor.Caret().Offset, boundary);
	}

	TEST_F(TextEditorTest, VerticalMoveKeepsThePreferredColumn)
	{
		auto content = std::string("aaaa bbbb cccc dddd");
		auto layout = LayoutOf(content, 16.0F, 40.0F, true);
		ASSERT_GE(layout->Lines.size(), 3U);

		TextEditor editor;
		editor.SetText(content);
		editor.SetCaret({.Offset = 2});

		auto startX = mocca::mtext::TextGeometry::CaretAt(
						  *layout,
						  editor.Caret(),
						  40.0F,
						  TextAlignment::Start
		)
						  .X;

		Move(editor, CaretMove::LineDown, false, *layout, 40.0F);
		Move(editor, CaretMove::LineDown, false, *layout, 40.0F);
		auto downX = mocca::mtext::TextGeometry::CaretAt(
						 *layout,
						 editor.Caret(),
						 40.0F,
						 TextAlignment::Start
		)
						 .X;
		EXPECT_NEAR(downX, startX, 0.5F);

		Move(editor, CaretMove::LineUp, false, *layout, 40.0F);
		Move(editor, CaretMove::LineUp, false, *layout, 40.0F);
		EXPECT_EQ(editor.Caret().Offset, 2U);
	}

	TEST_F(TextEditorTest, LineStartEndStayOnLine)
	{
		auto content = std::string("alpha beta gamma");
		auto layout = LayoutOf(content, 16.0F, 45.0F, true);
		ASSERT_GE(layout->Lines.size(), 2U);

		auto secondStart = layout->Lines[1].Start;
		TextEditor editor;
		editor.SetText(content);
		editor.SetCaret({.Offset = secondStart + 1});

		Move(editor, CaretMove::LineStart, false, *layout, 45.0F);
		EXPECT_EQ(editor.Caret().Offset, secondStart);

		Move(editor, CaretMove::LineEnd, false, *layout, 45.0F);
		EXPECT_EQ(editor.Caret().Offset, layout->Lines[1].End);
		EXPECT_LT(editor.Caret().Offset, content.size());
	}

	TEST_F(TextEditorTest, PageMoveClampsToLastLine)
	{
		auto content = std::string("alpha beta gamma");
		auto layout = LayoutOf(content, 16.0F, 45.0F, true);

		TextEditor editor;
		editor.SetText(content);
		editor.PageLines = 2;

		ASSERT_GE(layout->Lines.size(), 3U);

		Move(editor, CaretMove::PageDown, false, *layout, 45.0F);
		EXPECT_EQ(editor.Caret().Offset, layout->Lines[2].Start);

		Move(editor, CaretMove::PageDown, false, *layout, 45.0F);
		Move(editor, CaretMove::PageDown, false, *layout, 45.0F);
		EXPECT_EQ(editor.Caret().Offset, layout->Lines.back().Start);

		Move(editor, CaretMove::PageUp, false, *layout, 45.0F);
		Move(editor, CaretMove::PageUp, false, *layout, 45.0F);
		Move(editor, CaretMove::PageUp, false, *layout, 45.0F);
		EXPECT_EQ(editor.Caret().Offset, 0U);
	}

	TEST_F(TextEditorTest, MovesAtDocEdgesInert)
	{
		auto layout = LayoutOf("ab");

		TextEditor editor;
		editor.SetText("ab");
		editor.SetCaret({.Offset = 0});

		Move(editor, CaretMove::GraphemeLeft, false, *layout);
		Move(editor, CaretMove::WordLeft, false, *layout);
		Move(editor, CaretMove::DocStart, false, *layout);
		EXPECT_EQ(editor.Caret().Offset, 0U);

		editor.SetCaret({.Offset = 2});
		Move(editor, CaretMove::GraphemeRight, false, *layout);
		Move(editor, CaretMove::WordRight, false, *layout);
		Move(editor, CaretMove::DocEnd, false, *layout);
		EXPECT_EQ(editor.Caret().Offset, 2U);
	}

	TEST_F(TextEditorTest, InsertSanitizesInvalidUtf8)
	{
		TextEditor editor;

		editor.InsertText(
			"a\xFF"
			"b"
		);

		EXPECT_EQ(
			editor.Text(),
			"a\xEF\xBF\xBD"
			"b"
		);
	}

	TEST_F(TextEditorTest, SetSelectionClampsToText)
	{
		TextEditor editor;
		editor.SetText("abc");

		editor.SetSelection(Selection(1, 99));
		EXPECT_EQ(editor.Selection().Active, 3U);

		editor.SetSelection(Selection(99, 99));
		EXPECT_EQ(editor.Selection().Start(), 3U);
		EXPECT_TRUE(editor.Selection().IsEmpty());
	}

	TEST_F(TextEditorTest, UndoHistoryBounded)
	{
		TextEditor editor;

		for (int i = 0; i < 200; ++i)
		{
			editor.InsertText("x");
			editor.BreakUndoCoalescing();
		}

		int undos = 0;
		while (editor.CanUndo())
		{
			editor.Undo();
			undos++;
			ASSERT_LT(undos, 500);
		}

		EXPECT_LE(undos, 128);
		EXPECT_FALSE(editor.Text().empty());
	}

	TEST_F(TextEditorTest, PreeditNeverEntersUndoStack)
	{
		TextEditor editor;
		editor.SetText("ab");
		editor.BreakUndoCoalescing();

		editor.SetPreedit("XX", 2, 2);
		editor.CancelPreedit();

		EXPECT_FALSE(editor.CanUndo());
	}

	TEST_F(TextEditorTest, DeleteDuringCompositionCancelsThenDeletes)
	{
		TextEditor editor;
		editor.SetText("ab");
		editor.SetCaret({.Offset = 2});

		editor.SetPreedit("XX", 2, 2);
		editor.DeleteBackward();

		EXPECT_FALSE(editor.HasComposition());
		EXPECT_EQ(editor.Text(), "a");
	}

	TEST_F(TextEditorTest, CommitWithoutPreeditInsertsAtCaret)
	{
		TextEditor editor;
		editor.SetText("ab");
		editor.SetCaret({.Offset = 1});

		editor.CommitText("Z");

		EXPECT_EQ(editor.Text(), "aZb");
		EXPECT_EQ(editor.Caret().Offset, 2U);
	}

	TEST_F(TextEditorTest, WordDeleteForwardGoesToNextWordEnd)
	{
		TextEditor editor;
		editor.SetText("foo   bar baz");
		editor.SetCaret({.Offset = 3});

		editor.DeleteForward(true);

		EXPECT_EQ(editor.Text(), "foo baz");
	}

	TEST_F(TextEditorTest, ObscureMasksOneGlyphPerCluster)
	{
		TextEditor editor;
		editor.Obscure = mocca::mtext::ObscureMode::Password;
		editor.SetText("hello");

		EXPECT_EQ(editor.Text(), "hello");
		EXPECT_EQ(editor.SelectedText(), "");
		EXPECT_EQ(
			editor.DisplayText(),
			"\xE2\x80\xA2\xE2\x80\xA2\xE2\x80\xA2\xE2\x80\xA2\xE2\x80\xA2"
		);

		editor.SetText("a\xF0\x9F\x91\xA8\xE2\x80\x8D\xF0\x9F\x91\xA9");
		EXPECT_EQ(editor.DisplayText(), "\xE2\x80\xA2\xE2\x80\xA2");
	}

	TEST_F(TextEditorTest, ObscureDisplayOffsetsFollowMask)
	{
		TextEditor editor;
		editor.Obscure = mocca::mtext::ObscureMode::Password;
		editor.SetText("hello");
		editor.SetCaret({.Offset = 2});

		EXPECT_EQ(editor.CaretInDisplay().Offset, 6U);

		editor.SetSelection(Selection(1, 4));
		auto [start, end] = editor.SelectionInDisplay();
		EXPECT_EQ(start, 3U);
		EXPECT_EQ(end, 12U);
		EXPECT_EQ(editor.SelectedText(), "ell");
	}

	TEST_F(TextEditorTest, ObscureMasksComposition)
	{
		TextEditor editor;
		editor.Obscure = mocca::mtext::ObscureMode::Password;
		editor.SetCaret({.Offset = 0});

		editor.SetPreedit("ab", 2, 2);

		EXPECT_EQ(editor.DisplayText(), "\xE2\x80\xA2\xE2\x80\xA2");
		auto [begin, end] = editor.CompositionRange();
		EXPECT_EQ(begin, 0U);
		EXPECT_EQ(end, 6U);
		EXPECT_EQ(editor.CaretInDisplay().Offset, 6U);
	}

	TEST_F(TextEditorTest, ObscureKeepsEditingModelOffsets)
	{
		TextEditor editor;
		editor.Obscure = mocca::mtext::ObscureMode::Password;
		editor.SetText("abcd");
		editor.SetCaret({.Offset = 4});

		editor.DeleteBackward();
		editor.InsertText("Z");

		EXPECT_EQ(editor.Text(), "abcZ");
		EXPECT_EQ(
			editor.DisplayText(),
			"\xE2\x80\xA2\xE2\x80\xA2\xE2\x80\xA2\xE2\x80\xA2"
		);
	}

	TEST_F(TextEditorTest, VerticalArrowsOnSingleLineGoToEdges)
	{
		auto layout = LayoutOf("hello");

		TextEditor editor;
		editor.SetText("hello");
		editor.SetCaret({.Offset = 3});

		Move(editor, CaretMove::LineUp, false, *layout);
		EXPECT_EQ(editor.Caret().Offset, 0U);

		editor.SetCaret({.Offset = 3});
		Move(editor, CaretMove::LineDown, false, *layout);
		EXPECT_EQ(editor.Caret().Offset, 5U);
	}

}
