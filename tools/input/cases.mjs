const S = (text) => ({ text });
const K = (key, ...mods) => ({ key, mods });
const CLICK = (at, count = 1) => ({ click: { at, count } });
const DRAG = (from, to) => ({ drag: { from, to } });
const CARET = (at) => ({ sel: [at, at] });
const SEL = (a, b) => ({ sel: [a, b] });

export const cases = [
	{
		name: "type.basic",
		field: { value: "" },
		steps: [
			{ focus: true },
			S("hello"),
			K("Backspace"),
			K("Delete"),
			CARET(1),
			S("X"),
		],
	},
	{
		name: "type.overSelection",
		field: { value: "hello world" },
		steps: [{ focus: true }, SEL(6, 11), S("there"), K("Backspace")],
	},
	{
		name: "type.perChar",
		field: { value: "" },
		steps: [
			{ focus: true },
			S("a"),
			S("b"),
			S("c"),
			K("ArrowLeft"),
			S("Z"),
		],
	},
	{
		name: "type.surrogateAndZwj",
		field: { value: "A" },
		steps: [
			{ focus: true },
			CARET(1),
			S("\u{1F3F3}\u{FE0F}\u{200D}\u{1F308}"),
			K("Backspace"),
		],
	},

	{
		name: "caret.arrows",
		field: { value: "hello" },
		steps: [
			{ focus: true },
			CARET(5),
			K("ArrowRight"),
			K("ArrowLeft"),
			K("ArrowLeft"),
			K("ArrowUp"),
			K("ArrowDown"),
		],
	},
	{
		name: "caret.word",
		field: { value: "foo bar.baz" },
		steps: [
			{ focus: true },
			CARET(11),
			K("ArrowLeft", "ctrl"),
			K("ArrowLeft", "ctrl"),
			K("ArrowLeft", "ctrl"),
			K("ArrowRight", "ctrl"),
			K("ArrowRight", "ctrl"),
		],
	},
	{
		name: "caret.wordSpaces",
		field: { value: "foo   bar" },
		steps: [
			{ focus: true },
			CARET(3),
			K("ArrowRight", "ctrl"),
			K("ArrowRight", "ctrl"),
			CARET(1),
			K("ArrowRight", "ctrl"),
		],
	},
	{
		name: "caret.punct",
		field: { value: "foo.bar" },
		steps: [
			{ focus: true },
			CARET(7),
			K("ArrowLeft", "ctrl"),
			K("ArrowLeft", "ctrl"),
			K("ArrowLeft", "ctrl"),
			K("ArrowRight", "ctrl"),
			K("ArrowRight", "ctrl"),
			K("ArrowRight", "ctrl"),
		],
	},
	{
		name: "caret.apostrophe",
		field: { value: "don't stop" },
		steps: [
			{ focus: true },
			CARET(10),
			K("ArrowLeft", "ctrl"),
			K("ArrowLeft", "ctrl"),
			K("ArrowRight", "ctrl"),
			K("ArrowRight", "ctrl"),
		],
	},
	{
		name: "caret.hyphen",
		field: { value: "a-b-c" },
		steps: [
			{ focus: true },
			CARET(5),
			K("ArrowLeft", "ctrl"),
			K("ArrowLeft", "ctrl"),
			K("ArrowLeft", "ctrl"),
		],
	},
	{
		name: "click.wordPunct",
		field: { value: "foo.bar" },
		steps: [{ focus: true }, CLICK(5, 2), CLICK(1, 2)],
	},
	{
		name: "caret.homeEnd",
		field: { value: "hello world" },
		steps: [
			{ focus: true },
			CARET(5),
			K("End"),
			K("Home"),
			K("End", "ctrl"),
			K("Home", "ctrl"),
		],
	},
	{
		name: "caret.shiftArrows",
		field: { value: "hello" },
		steps: [
			{ focus: true },
			CARET(1),
			K("ArrowRight", "shift"),
			K("ArrowRight", "shift"),
			K("ArrowLeft", "shift"),
			K("ArrowLeft", "shift"),
			K("ArrowLeft", "shift"),
		],
	},
	{
		name: "caret.collapseOnArrow",
		field: { value: "hello" },
		steps: [
			{ focus: true },
			SEL(1, 4),
			K("ArrowRight"),
			SEL(1, 4),
			K("ArrowLeft"),
		],
	},
	{
		name: "caret.verticalKeepsLine",
		field: { tag: "textarea", value: "one\ntwo\nthree" },
		steps: [
			{ focus: true },
			CARET(1),
			K("ArrowDown"),
			K("ArrowDown"),
			K("ArrowDown"),
			K("ArrowUp"),
		],
	},

	{
		name: "delete.ctrlBackspace",
		field: { value: "foo bar  " },
		steps: [
			{ focus: true },
			CARET(9),
			K("Backspace", "ctrl"),
			K("Backspace", "ctrl"),
		],
	},
	{
		name: "delete.ctrlDelete",
		field: { value: "foo   bar baz" },
		steps: [
			{ focus: true },
			CARET(3),
			K("Delete", "ctrl"),
			K("Delete", "ctrl"),
		],
	},
	{
		name: "delete.wordInside",
		field: { value: "foo.bar" },
		steps: [{ focus: true }, CARET(7), K("Backspace", "ctrl")],
	},
	{
		name: "delete.combiningMark",
		field: { value: "ae\u0301" },
		steps: [{ focus: true }, CARET(2), K("Backspace")],
	},

	{
		name: "undo.typedBurst",
		field: { value: "" },
		steps: [
			{ focus: true },
			{ type: "abc" },
			{ type: "de" },
			K("z", "ctrl"),
			K("z", "ctrl"),
		],
	},
	{
		name: "undo.coalescing",
		field: { value: "" },
		steps: [
			{ focus: true },
			S("a"),
			S("b"),
			K("Backspace"),
			K("z", "ctrl"),
			K("z", "ctrl"),
			K("y", "ctrl"),
		],
	},
	{
		name: "undo.arrowBreaksGroup",
		field: { value: "" },
		steps: [
			{ focus: true },
			S("ab"),
			K("ArrowLeft"),
			S("cd"),
			K("z", "ctrl"),
			K("z", "ctrl"),
			K("z", "ctrl"),
		],
	},
	{
		name: "undo.afterPaste",
		field: { value: "" },
		steps: [
			{ focus: true },
			S("ab"),
			{ clipboard: "XY" },
			K("v", "ctrl"),
			K("z", "ctrl"),
		],
	},
	{
		name: "undo.newEditDropsRedo",
		field: { value: "" },
		steps: [
			{ focus: true },
			S("ab"),
			K("z", "ctrl"),
			K("z", "ctrl", "shift"),
			S("Q"),
			K("y", "ctrl"),
		],
	},

	{
		name: "click.middle",
		field: { value: "hello" },
		steps: [{ focus: true }, CLICK(3), CLICK(0)],
	},
	{
		name: "click.trailing",
		field: { value: "abc" },
		steps: [{ focus: true }, CLICK(3), { clickFar: true }],
	},
	{
		name: "click.double",
		field: { value: "foo bar baz" },
		steps: [{ focus: true }, CLICK(5, 2), CLICK(9, 2)],
	},
	{
		name: "click.triple",
		field: { value: "foo bar" },
		steps: [{ focus: true }, CLICK(2, 3)],
	},
	{
		name: "click.shiftExtend",
		field: { value: "hello" },
		steps: [
			{ focus: true },
			CARET(1),
			{ click: { at: 4, count: 1, shift: true } },
		],
	},
	{
		name: "drag.select",
		field: { value: "hello world" },
		steps: [{ focus: true }, DRAG(2, 8)],
	},
	{
		name: "click.wordThenShift",
		field: { value: "foo bar baz" },
		steps: [
			{ focus: true },
			CLICK(5, 2),
			{ click: { at: 9, count: 1, shift: true } },
		],
	},

	{
		name: "focus.tabIntoFilled",
		field: { value: "hello" },
		steps: [{ tab: true }, K("Tab")],
	},
	{
		name: "focus.programmatic",
		field: { value: "hello" },
		steps: [{ focus: true }, { blur: true }, { focus: true }],
	},
	{
		name: "focus.selectAll",
		field: { value: "hello world" },
		steps: [
			{ focus: true },
			CARET(5),
			K("a", "ctrl"),
			K("a", "ctrl"),
			S("X"),
		],
	},

	{
		name: "limit.paste",
		field: { value: "", maxlength: 4 },
		steps: [{ focus: true }, S("abcdefgh"), S("z")],
	},
	{
		name: "readonly.field",
		field: { value: "hello", readonly: true },
		steps: [
			{ focus: true },
			K("Backspace"),
			S("X"),
			K("a", "ctrl"),
			K("c", "ctrl"),
		],
	},
	{
		name: "disabled.field",
		field: { value: "hello", disabled: true },
		steps: [{ focus: true }, CLICK(2), K("Backspace")],
	},

	{
		name: "clipboard.copyCutPaste",
		field: { value: "hello" },
		steps: [
			{ focus: true },
			SEL(0, 3),
			K("c", "ctrl"),
			CARET(5),
			K("v", "ctrl"),
			SEL(1, 4),
			K("x", "ctrl"),
			K("v", "ctrl"),
		],
	},
	{
		name: "clipboard.passwordCopy",
		field: { value: "secret", type: "password" },
		steps: [
			{ focus: true },
			K("a", "ctrl"),
			K("c", "ctrl"),
			K("x", "ctrl"),
		],
	},

	{
		name: "ime.compose",
		field: { value: "ab" },
		steps: [
			{ focus: true },
			CARET(1),
			{ compose: "\u306b\u307b\u3093" },
			{ compose: "\u65e5\u672c\u8a9e" },
		],
	},
	{
		name: "ime.cancel",
		field: { value: "ab" },
		steps: [{ focus: true }, CARET(1), { compose: "\u306b" }, K("Escape")],
	},

	{
		name: "veto.insert",
		field: { value: "ab" },
		steps: [
			{ focus: true },
			{ veto: ["insertText"] },
			S("X"),
			{ veto: [] },
			S("X"),
		],
	},
	{
		name: "veto.delete",
		field: { value: "abc" },
		steps: [
			{ focus: true },
			CARET(2),
			{ veto: ["deleteContentBackward"] },
			K("Backspace"),
			{ veto: [] },
			K("Backspace"),
		],
	},
	{
		name: "veto.paste",
		field: { value: "ab" },
		steps: [
			{ focus: true },
			{ clipboard: "XY" },
			{ veto: ["insertFromPaste"] },
			CARET(2),
			K("v", "ctrl"),
			{ veto: [] },
			K("v", "ctrl"),
		],
	},
];
