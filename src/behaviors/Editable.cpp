#include "behaviors/Editable.h"
#include "behaviors/Primitive.h"
#include "core/Hooks.h"
#include "text/TextKeymap.h"
#include "text/Unicode.h"
#include <algorithm>
#include <utility>

namespace mocca::behaviors::input
{
	struct EditableTextState : Primitive
	{
		mtext::TextEditor Editor;
		EditableTextOptions Options;
		std::function<void()> Rerender;
		NodeRef* Ref = nullptr;
		NodeRef* TextRef = nullptr;
		std::weak_ptr<EditableTextState> Self;
		EventView Events;

		double LastClickMs = -1.0e9;
		Vector2 LastClickPos{};
		int ClickCount = 0;
		int LastGranularity = 1;
		bool Dragging = false;

		std::uint64_t Activity = 0;
		bool Seeded = false;
	};

	namespace
	{
		using mtext::ObscureMode;

		auto StateKey() -> const behaviors::PrimitiveKey<EditableTextState>&
		{
			static const behaviors::PrimitiveKey<EditableTextState> Key{
				"editable-text"
			};
			return Key;
		}

		void Bump(EditableTextState& st)
		{
			if (st.Rerender)
			{
				st.Rerender();
			}
		}

		void Activity(EditableTextState& st)
		{
			++st.Activity;
			Bump(st);
		}

		auto SurfaceOf(EditableTextState& st) -> class Surface*
		{
			return st.Ref != nullptr ? st.Ref->Surface() : nullptr;
		}

		auto PrimaryOf(EditableTextState& st) -> PrimaryModifier
		{
			auto* surface = SurfaceOf(st);
			return surface != nullptr ? surface->GetPrimaryModifier()
									  : PrimaryModifier::Ctrl;
		}

		auto Fire(EditableTextState& st, BeforeInputEvent& payload) -> bool
		{
			if (st.Ref != nullptr && st.Ref->Valid())
			{
				st.Ref->Emit(events::BeforeInput, payload);
			}

			return !(payload.Cancelable && payload.Details.Canceled);
		}

		void EmitInput(
			EditableTextState& st,
			InputType type,
			std::optional<std::string> data,
			bool composing,
			behaviors::ChangeSource source = behaviors::ChangeSource::Keyboard
		)
		{
			if (st.Ref == nullptr || !st.Ref->Valid())
			{
				return;
			}

			InputEvent payload{
				.Type = type,
				.Value = st.Editor.Text(),
				.Data = std::move(data),
				.Composing = composing,
				.Source = source,
			};
			st.Ref->Emit(events::Input, payload);
		}

		auto CurrentTarget(const EditableTextState& st)
			-> std::pair<uint32_t, uint32_t>
		{
			return {
				st.Editor.Selection().Start(),
				st.Editor.Selection().End(),
			};
		}

		auto Truncate(EditableTextState& st, std::string_view data)
			-> std::string
		{
			if (st.Options.MaxGraphemes < 0)
			{
				return std::string(data);
			}

			auto total = static_cast<int64_t>(
				mtext::Unicode::CountGraphemes(st.Editor.Text())
			);
			auto replaced = static_cast<int64_t>(mtext::Unicode::CountGraphemes(
				std::string_view(st.Editor.Text())
					.substr(
						st.Editor.Selection().Start(),
						st.Editor.Selection().End() -
							st.Editor.Selection().Start()
					)
			));
			auto room = static_cast<int64_t>(st.Options.MaxGraphemes) -
						(total - replaced);
			if (room <= 0)
			{
				return {};
			}

			if (std::cmp_less_equal(mtext::Unicode::CountGraphemes(data),
				room))
			{
				return std::string(data);
			}

			uint32_t cursor = 0;
			int64_t taken = 0;
			while (cursor < data.size() && taken < room)
			{
				cursor = mtext::Unicode::NextGraphemeBoundary(data, cursor);
				taken++;
			}

			return std::string(data.substr(0, cursor));
		}

		void DoInsert(
			EditableTextState& st,
			InputType type,
			std::string_view text,
			behaviors::ChangeSource source
		)
		{
			BeforeInputEvent payload{
				.Type = type,
				.Data = Truncate(st, text),
				.TargetStart = CurrentTarget(st).first,
				.TargetEnd = CurrentTarget(st).second,
			};

			if (!Fire(st, payload))
			{
				return;
			}

			if (st.Options.ReadOnly)
			{
				return;
			}

			auto before = st.Editor.Text();
			auto data = payload.Data.value_or(std::string(text));

			st.Editor.InsertText(data);

			if (st.Editor.Text() != before)
			{
				EmitInput(st, type, data, false, source);
			}

			Activity(st);
		}

		void
		DoDelete(EditableTextState& st, InputType type, bool word, bool forward)
		{
			if (st.Options.ReadOnly)
			{
				return;
			}

			BeforeInputEvent payload{
				.Type = type,
				.TargetStart = CurrentTarget(st).first,
				.TargetEnd = CurrentTarget(st).second,
			};

			if (!Fire(st, payload))
			{
				return;
			}

			auto before = st.Editor.Text();

			if (forward)
			{
				st.Editor.DeleteForward(word);
			}
			else
			{
				st.Editor.DeleteBackward(word);
			}

			if (st.Editor.Text() != before)
			{
				EmitInput(st, type, std::nullopt, false);
			}

			Activity(st);
		}

		void DoClipboard(EditableTextState& st, mtext::EditCommand command)
		{
			auto selected = st.Editor.SelectedText();
			bool obscure = st.Options.Obscure != ObscureMode::None;

			switch (command)
			{
			case mtext::EditCommand::Copy:
				if (selected.empty() || obscure)
				{
					return;
				}
				Surface::SetClipboardText(selected);
				return;

			case mtext::EditCommand::Cut:
				if (selected.empty() || obscure || st.Options.ReadOnly)
				{
					return;
				}
				{
					BeforeInputEvent payload{
						.Type = InputType::DeleteByCut,
						.Data = selected,
						.TargetStart = CurrentTarget(st).first,
						.TargetEnd = CurrentTarget(st).second,
					};
					if (!Fire(st, payload))
					{
						return;
					}

					Surface::SetClipboardText(selected);
					st.Editor.DeleteBackward();
					EmitInput(st, InputType::DeleteByCut, selected, false);
					Activity(st);
				}
				return;

			case mtext::EditCommand::Paste:
				if (st.Options.ReadOnly)
				{
					return;
				}
				{
					auto text = Surface::GetClipboardText();
					if (text.empty())
					{
						return;
					}

					DoInsert(
						st,
						InputType::InsertFromPaste,
						text,
						behaviors::ChangeSource::Pointer
					);
				}
				return;

			default:
				return;
			}
		}

		void DoHistory(EditableTextState& st, bool redo)
		{
			if (st.Options.ReadOnly)
			{
				return;
			}

			bool available = redo ? st.Editor.CanRedo() : st.Editor.CanUndo();
			if (!available)
			{
				return;
			}

			BeforeInputEvent payload{
				.Type = redo ? InputType::HistoryRedo : InputType::HistoryUndo,
			};
			if (!Fire(st, payload))
			{
				return;
			}

			auto before = st.Editor.Text();
			if (redo)
			{
				st.Editor.Redo();
			}
			else
			{
				st.Editor.Undo();
			}

			if (st.Editor.Text() != before)
			{
				EmitInput(
					st,
					redo ? InputType::HistoryRedo : InputType::HistoryUndo,
					std::nullopt,
					false
				);
			}

			Activity(st);
		}

		auto LayoutOf(EditableTextState& st)
			-> std::shared_ptr<const mtext::TextLayout>
		{
			return st.TextRef != nullptr ? st.TextRef->TextLayout() : nullptr;
		}

		void ApplyMove(EditableTextState& st, const mtext::EditAction& action)
		{
			auto layout = LayoutOf(st);
			if (layout == nullptr || layout->Lines.empty())
			{
				return;
			}

			st.Editor.Move(
				action.Move,
				action.Extend,
				*layout,
				layout->Size.X,
				styles::TextAlignment::Start
			);
			Activity(st);
		}

		void OnKey(EditableTextState& st, KeyEvent& event)
		{
			if (st.Options.Disabled)
			{
				return;
			}

			auto action = mtext::EditAction::ResolveEditKey(
				event,
				st.Options.Multiline,
				PrimaryOf(st)
			);

			switch (action.Command)
			{
			case mtext::EditCommand::None:
				return;

			case mtext::EditCommand::Move:
				event.StopPropagation = true;
				ApplyMove(st, action);
				return;

			case mtext::EditCommand::DeleteBackward:
				event.StopPropagation = true;
				DoDelete(st, InputType::DeleteContentBackward, false, false);
				return;

			case mtext::EditCommand::DeleteWordBackward:
				event.StopPropagation = true;
				DoDelete(st, InputType::DeleteWordBackward, true, false);
				return;

			case mtext::EditCommand::DeleteForward:
				event.StopPropagation = true;
				DoDelete(st, InputType::DeleteContentForward, false, true);
				return;

			case mtext::EditCommand::DeleteWordForward:
				event.StopPropagation = true;
				DoDelete(st, InputType::DeleteWordForward, true, true);
				return;

			case mtext::EditCommand::SelectAll:
				event.StopPropagation = true;
				st.Editor.SelectAll();
				Activity(st);
				return;

			case mtext::EditCommand::Copy:
			case mtext::EditCommand::Cut:
			case mtext::EditCommand::Paste:
				event.StopPropagation = true;
				DoClipboard(st, action.Command);
				return;

			case mtext::EditCommand::Undo:
				event.StopPropagation = true;
				DoHistory(st, false);
				return;

			case mtext::EditCommand::Redo:
				event.StopPropagation = true;
				DoHistory(st, true);
				return;

			case mtext::EditCommand::InsertNewline:
				event.StopPropagation = true;
				DoInsert(
					st,
					InputType::InsertLineBreak,
					"\n",
					behaviors::ChangeSource::Keyboard
				);
				return;

			case mtext::EditCommand::InsertTab:
				event.StopPropagation = true;
				DoInsert(
					st,
					InputType::InsertText,
					"\t",
					behaviors::ChangeSource::Keyboard
				);
				return;

			case mtext::EditCommand::Submit:
			{
				event.StopPropagation = true;
				SubmitEvent payload{
					.Source = behaviors::ChangeSource::Keyboard,
				};
				if (st.Ref != nullptr && st.Ref->Valid())
				{
					st.Ref->Emit(events::Submit, payload);
				}
				return;
			}
			}
		}

		void OnText(EditableTextState& st, TextEvent& event)
		{
			if (st.Options.Disabled)
			{
				return;
			}

			if (event.EventType == TextEvent::Type::Preedit)
			{
				BeforeInputEvent payload{
					.Type = InputType::InsertCompositionText,
					.Data = event.Text,
					.Cancelable = false,
				};

				if (event.Text.empty())
				{
					payload.Type = InputType::DeleteCompositionText;
					st.Editor.CancelPreedit();
				}
				else
				{
					st.Editor.SetPreedit(
						event.Text,
						static_cast<uint32_t>(event.PreeditCursorBegin),
						static_cast<uint32_t>(event.PreeditCursorEnd)
					);
				}

				Fire(st, payload);

				if (!st.Options.ReadOnly)
				{
					EmitInput(st, payload.Type, event.Text, true);
				}

				Activity(st);
				return;
			}

			bool wasComposing = st.Editor.HasComposition();
			DoInsert(
				st,
				wasComposing ? InputType::InsertCompositionText
							 : InputType::InsertText,
				event.Text,
				behaviors::ChangeSource::Keyboard
			);
		}

		auto PointOf(EditableTextState& st, const PointerEvent& event)
			-> std::optional<mtext::TextPosition>
		{
			if (st.TextRef == nullptr || !st.TextRef->Valid())
			{
				return std::nullopt;
			}

			return st.TextRef->PositionAtPoint({.X = event.X, .Y = event.Y});
		}

		void OnPointerDown(EditableTextState& st, PointerEvent& event)
		{
			if (st.Options.Disabled)
			{
				if (auto position = PointOf(st, event))
				{
					if (auto layout = LayoutOf(st))
					{
						st.Editor.PressAt(*position, event.Mods, 1, *layout);
						st.Dragging = false;
						Bump(st);
					}
				}
				return;
			}

			event.StopPropagation = true;

			auto* surface = SurfaceOf(st);
			auto* node = st.Ref;
			if (surface == nullptr || node == nullptr || !node->Valid())
			{
				return;
			}

			node->Focus(FocusReason::Pointer);
			surface->CapturePointer(node->Id(), event.PointerId);

			double now = 0.0;
			if (auto* ctx = useContext())
			{
				now = ctx->TimeMs();
			}

			auto dx = event.X - st.LastClickPos.X;
			auto dy = event.Y - st.LastClickPos.Y;
			bool near = ((dx * dx) + (dy * dy)) <= (st.Options.DoubleClickSlop *
													st.Options.DoubleClickSlop);
			bool soon = (now - st.LastClickMs) <= st.Options.DoubleClickMs;

			int granularity = 1;
			if (event.Mods.Shift)
			{
				granularity = std::max(1, st.LastGranularity);
			}
			else
			{
				st.ClickCount = (near && soon) ? st.ClickCount + 1 : 1;
				granularity = st.ClickCount;
				st.LastGranularity = st.ClickCount;
			}

			st.LastClickMs = now;
			st.LastClickPos = {.X = event.X, .Y = event.Y};

			auto position = PointOf(st, event);
			auto layout = LayoutOf(st);
			if (!position.has_value() || layout == nullptr)
			{
				return;
			}

			st.Dragging = true;
			st.Editor.PressAt(*position, event.Mods, granularity, *layout);
			Activity(st);
		}

		void OnPointerMove(EditableTextState& st, PointerEvent& event)
		{
			if (!st.Dragging || st.Options.Disabled)
			{
				return;
			}

			event.StopPropagation = true;

			auto position = PointOf(st, event);
			auto layout = LayoutOf(st);
			if (!position.has_value() || layout == nullptr)
			{
				return;
			}

			st.Editor.DragTo(*position, *layout);
			Activity(st);
		}

		void OnPointerUp(EditableTextState& st, PointerEvent& event)
		{
			if (!st.Dragging)
			{
				return;
			}

			event.StopPropagation = true;
			st.Dragging = false;
			st.Editor.PointerUp();

			if (auto* surface = SurfaceOf(st))
			{
				surface->ReleasePointer(event.PointerId);
			}
		}

		void OnFocus(EditableTextState& st, FocusEvent& event)
		{
			st.Editor.BreakUndoCoalescing();

			if (event.Reason == FocusReason::Keyboard &&
				!st.Options.Multiline && !st.Options.ReadOnly &&
				!st.Options.Disabled)
			{
				st.Editor.SelectAll();
			}

			Activity(st);
		}

		void OnBlur(EditableTextState& st, FocusEvent& /* */)
		{
			st.Editor.BreakUndoCoalescing();
			st.Editor.CancelPreedit();
			st.Dragging = false;
			Bump(st);
		}

		void OnA11y(EditableTextState& st, A11yActionEvent& event)
		{
			if (event.Action != A11yAction::SetValue || st.Options.ReadOnly ||
				st.Options.Disabled)
			{
				return;
			}

			DoInsert(
				st,
				InputType::InsertText,
				event.Value,
				behaviors::ChangeSource::AssistiveTechnology
			);
		}

		auto MakeEvents(const std::weak_ptr<EditableTextState>& weak)
			-> EventView
		{
			return EventView{
				on(::mocca::events::PointerDown,
				   [weak](PointerEvent& ev) -> void
				   {
					   if (auto st = weak.lock())
					   {
						   OnPointerDown(*st, ev);
					   }
				   }),
				on(::mocca::events::PointerMove,
				   [weak](PointerEvent& ev) -> void
				   {
					   if (auto st = weak.lock())
					   {
						   OnPointerMove(*st, ev);
					   }
				   }),
				on(::mocca::events::PointerUp,
				   [weak](PointerEvent& ev) -> void
				   {
					   if (auto st = weak.lock())
					   {
						   OnPointerUp(*st, ev);
					   }
				   }),
				on(::mocca::events::PointerCancel,
				   [weak](PointerEvent& ev) -> void
				   {
					   if (auto st = weak.lock())
					   {
						   OnPointerUp(*st, ev);
					   }
				   }),
				on(::mocca::events::KeyDown,
				   [weak](KeyEvent& ev) -> void
				   {
					   if (auto st = weak.lock())
					   {
						   OnKey(*st, ev);
					   }
				   }),
				on(::mocca::events::KeyRepeat,
				   [weak](KeyEvent& ev) -> void
				   {
					   if (auto st = weak.lock())
					   {
						   OnKey(*st, ev);
					   }
				   }),
				on(::mocca::events::TextInput,
				   [weak](TextEvent& ev) -> void
				   {
					   if (auto st = weak.lock())
					   {
						   OnText(*st, ev);
					   }
				   }),
				on(::mocca::events::Focus,
				   [weak](FocusEvent& ev) -> void
				   {
					   if (auto st = weak.lock())
					   {
						   OnFocus(*st, ev);
					   }
				   }),
				on(::mocca::events::Blur,
				   [weak](FocusEvent& ev) -> void
				   {
					   if (auto st = weak.lock())
					   {
						   OnBlur(*st, ev);
					   }
				   }),
				on(::mocca::events::A11yAction,
				   [weak](A11yActionEvent& ev) -> void
				   {
					   if (auto st = weak.lock())
					   {
						   OnA11y(*st, ev);
					   }
				   }),
			};
		}

		void AdoptValue(EditableTextState& st, const std::string& next)
		{
			auto previous = st.Editor.Text();
			auto selection = st.Editor.Selection();

			auto limit = std::min(previous.size(), next.size());
			std::size_t prefix = 0;
			while (prefix < limit && previous[prefix] == next[prefix])
			{
				++prefix;
			}

			std::size_t suffix = 0;
			while (suffix < limit - prefix &&
				   previous[previous.size() - 1 - suffix] ==
					   next[next.size() - 1 - suffix])
			{
				++suffix;
			}

			st.Editor.SetText(next);

			auto length = static_cast<std::int64_t>(next.size());
			auto delta = length - static_cast<std::int64_t>(previous.size());

			auto rebase = [&](std::uint32_t offset) -> std::uint32_t
			{
				if (offset <= prefix)
				{
					return offset;
				}

				if (offset >= previous.size() - suffix)
				{
					return static_cast<std::uint32_t>(std::clamp<std::int64_t>(
						static_cast<std::int64_t>(offset) + delta,
						0,
						length
					));
				}

				return static_cast<std::uint32_t>(std::clamp<std::int64_t>(
					static_cast<std::int64_t>(offset),
					static_cast<std::int64_t>(prefix),
					length - static_cast<std::int64_t>(suffix)
				));
			};

			st.Editor.SetSelection({
				.Anchor = rebase(selection.Anchor),
				.Active = rebase(selection.Active),
				.ActiveAffinity = selection.ActiveAffinity,
			});
		}

		auto MakeView(EditableTextState& st) -> EditableTextView
		{
			auto selection = st.Editor.SelectionInDisplay();
			auto composition = st.Editor.CompositionRange();
			bool focused = st.Ref != nullptr && st.Ref->IsFocused();

			EditableTextView view{
				.Display = st.Editor.DisplayText(),
				.SelectionStart = selection.first,
				.SelectionEnd = selection.second,
				.Caret = st.Editor.CaretInDisplay(),
				.CompositionStart = composition.first,
				.CompositionEnd = composition.second,
				.Empty = st.Editor.Text().empty(),
				.Composing = st.Editor.HasComposition(),
				.Focused = focused,
				.Activity = st.Activity,
			};
			return view;
		}
	}

	auto useEditableText(const EditableTextOptions& options) -> EditableText
	{
		auto handle = behaviors::useProvidePrimitive(
			StateKey(),
			[]() -> std::shared_ptr<EditableTextState>
			{ return std::make_shared<EditableTextState>(); }
		);

		auto* st = handle.Instance();
		auto [version, setVersion] = useState<std::uint32_t>(0);
		(void)version;

		st->Rerender = [setVersion]() -> void
		{
			setVersion(
				std::function<std::uint32_t(const std::uint32_t&)>{
					[](std::uint32_t value) -> std::uint32_t
					{ return value + 1; }
				}
			);
		};
		st->Self = handle.Shared();
		st->Options = options;
		st->Ref = options.Ref;
		st->TextRef = options.TextRef;

		st->Editor.Multiline = options.Multiline;
		st->Editor.ReadOnly = options.ReadOnly;
		st->Editor.MaxGraphemes = options.MaxGraphemes;
		st->Editor.Obscure = options.Obscure;

		if (!st->Seeded)
		{
			st->Seeded = true;
			st->Editor.SetText(
				options.Value.value_or(options.DefaultValue),
				true
			);
			st->Editor.CaretToEnd();
		}

		if (options.Value.has_value() && *options.Value != st->Editor.Text())
		{
			AdoptValue(*st, *options.Value);
		}

		if (st->Events.Empty())
		{
			st->Events = MakeEvents(handle.Shared());
		}

		auto view = MakeView(*st);

		useLayoutEffect(
			[st]() -> void
			{
				if (st->TextRef == nullptr || !st->TextRef->Valid())
				{
					return;
				}

				st->TextRef->ScrollRectIntoView(
					st->TextRef->CaretRect(st->Editor.CaretInDisplay())
				);
			},
			deps(
				view.Caret.Offset,
				static_cast<std::uint32_t>(view.Composing),
				static_cast<std::uint32_t>(view.Focused)
			)
		);

		EditableController controller;
		EditableController::Access::Bind(
			controller,
			Handle<EditableTextState>{handle.Shared()}
		);

		return EditableText{
			.Events = st->Events,
			.View = view,
			.Value = st->Editor.Text(),
			.Controller = std::move(controller),
		};
	}

	auto EditableController::Value() const -> std::string
	{
		auto* st = _link->State.Get();
		return st != nullptr ? st->Editor.Text() : std::string{};
	}

	auto EditableController::Selection() const -> std::pair<uint32_t, uint32_t>
	{
		auto* st = _link->State.Get();
		if (st == nullptr)
		{
			return {0, 0};
		}
		return {st->Editor.Selection().Start(), st->Editor.Selection().End()};
	}

	auto EditableController::HasFocus() const -> bool
	{
		auto* st = _link->State.Get();
		return st != nullptr && st->Ref != nullptr && st->Ref->IsFocused();
	}

	auto EditableController::SetValue(std::string_view value) const -> bool
	{
		auto state = _link->State.Shared();
		if (state == nullptr)
		{
			return false;
		}

		if (state->Options.ReadOnly || state->Options.Disabled)
		{
			return false;
		}

		auto before = state->Editor.Text();
		state->Editor.SetText(std::string(value));
		if (state->Editor.Text() == before)
		{
			return false;
		}

		EmitInput(
			*state,
			InputType::InsertText,
			std::nullopt,
			false,
			behaviors::ChangeSource::Programmatic
		);
		Bump(*state);
		return true;
	}

	auto EditableController::SetSelection(
		uint32_t anchor,
		uint32_t active
	) const -> void
	{
		if (auto state = _link->State.Shared())
		{
			state->Editor.SetSelection({.Anchor = anchor, .Active = active});
			Bump(*state);
		}
	}

	auto EditableController::Display() const -> std::string
	{
		auto state = _link->State.Shared();
		return state != nullptr ? state->Editor.DisplayText() : std::string{};
	}

	auto EditableController::DisplaySelection() const
		-> std::pair<uint32_t, uint32_t>
	{
		auto state = _link->State.Shared();
		return state != nullptr ? state->Editor.SelectionInDisplay()
								: std::pair<uint32_t, uint32_t>{0, 0};
	}

	auto EditableController::DisplayCaret() const -> uint32_t
	{
		auto state = _link->State.Shared();
		return state != nullptr ? state->Editor.CaretInDisplay().Offset : 0U;
	}

	auto EditableController::IsComposing() const -> bool
	{
		auto state = _link->State.Shared();
		return state != nullptr && state->Editor.HasComposition();
	}

	auto EditableController::SelectAll() const -> void
	{
		if (auto state = _link->State.Shared())
		{
			state->Editor.SelectAll();
			Bump(*state);
		}
	}

	auto EditableController::Focus() const -> void
	{
		if (auto state = _link->State.Shared();
			state != nullptr && state->Ref != nullptr)
		{
			state->Ref->Focus(FocusReason::Programmatic);
		}
	}

	auto EditableController::Blur() const -> void
	{
		if (auto state = _link->State.Shared();
			state != nullptr && state->Ref != nullptr)
		{
			state->Ref->Blur();
		}
	}

	auto EditableController::CaretRect() const -> Rectangle
	{
		auto state = _link->State.Shared();
		if (state == nullptr || state->TextRef == nullptr)
		{
			return {};
		}

		return state->TextRef->CaretRect(state->Editor.CaretInDisplay());
	}

	auto EditableController::CaretRectAt(uint32_t modelOffset) const
		-> Rectangle
	{
		auto state = _link->State.Shared();
		if (state == nullptr || state->TextRef == nullptr)
		{
			return {};
		}

		return state->TextRef->CaretRect(
			{.Offset = state->Editor.DisplayOffset(modelOffset)}
		);
	}
}
