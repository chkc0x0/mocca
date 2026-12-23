#pragma once
#include "behaviors/State.h"
#include "core/ElementEvents.h"
#include "core/NodeRef.h"
#include "text/TextEditor.h"
#include "text/TextGeometry.h"
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace mocca::behaviors::input
{
	enum class InputType : uint8_t
	{
		InsertText,
		InsertLineBreak,
		InsertFromPaste,
		DeleteContentBackward,
		DeleteContentForward,
		DeleteWordBackward,
		DeleteWordForward,
		DeleteByCut,
		InsertCompositionText,
		DeleteCompositionText,
		HistoryUndo,
		HistoryRedo,
	};

	enum class CompositionPhase : uint8_t
	{
		Start,
		Update,
		End,
	};

	struct BeforeInputEvent
	{
		InputType Type = InputType::InsertText;
		std::optional<std::string> Data;
		uint32_t TargetStart = 0;
		uint32_t TargetEnd = 0;
		bool Cancelable = true;
		behaviors::ChangeDetails Details;
	};

	struct InputEvent
	{
		InputType Type = InputType::InsertText;
		std::string Value;
		std::optional<std::string> Data;
		bool Composing = false;
		behaviors::ChangeSource Source = behaviors::ChangeSource::Keyboard;
	};

	struct SelectionChangeEvent
	{
		uint32_t Anchor = 0;
		uint32_t Active = 0;
	};

	struct CompositionEvent
	{
		CompositionPhase Phase = CompositionPhase::Update;
		std::string Text;
	};

	struct SubmitEvent
	{
		behaviors::ChangeSource Source = behaviors::ChangeSource::Keyboard;
		behaviors::ChangeDetails Details;
	};

	namespace events
	{
		inline constexpr CustomEvent<BeforeInputEvent> BeforeInput{};
		inline constexpr CustomEvent<InputEvent> Input{};
		inline constexpr CustomEvent<SelectionChangeEvent> SelectionChange{};
		inline constexpr CustomEvent<CompositionEvent> Composition{};
		inline constexpr CustomEvent<SubmitEvent> Submit{};
	}

	struct EditableTextOptions
	{
		NodeRef* Ref = nullptr;
		NodeRef* TextRef = nullptr;

		std::optional<std::string> Value;
		std::string DefaultValue;

		bool Multiline = false;
		bool ReadOnly = false;
		bool Disabled = false;
		int MaxGraphemes = -1;
		mtext::ObscureMode Obscure = mtext::ObscureMode::None;

		double DoubleClickMs = 500.0;
		float DoubleClickSlop = 6.0F;
	};

	struct EditableTextView
	{
		std::string Display;
		uint32_t SelectionStart = 0;
		uint32_t SelectionEnd = 0;
		mtext::TextPosition Caret;
		uint32_t CompositionStart = 0;
		uint32_t CompositionEnd = 0;
		bool Empty = true;
		bool Composing = false;
		bool Focused = false;
		std::uint64_t Activity = 0;
	};

	struct EditableTextState;

	template <class T> class Handle
	{
	public:
		Handle() = default;
		explicit Handle(std::weak_ptr<T> instance)
			: _instance(std::move(instance))
		{
		}

		[[nodiscard]] auto Get() const -> T*
		{
			return _instance.lock().get();
		}

		[[nodiscard]] auto Shared() const -> std::shared_ptr<T>
		{
			return _instance.lock();
		}

	private:
		std::weak_ptr<T> _instance;
	};

	class EditableController
	{
	public:
		EditableController() = default;

		struct Link
		{
			Handle<EditableTextState> State;
		};

		[[nodiscard]] auto Value() const -> std::string;
		[[nodiscard]] auto Selection() const -> std::pair<uint32_t, uint32_t>;
		[[nodiscard]] auto HasFocus() const -> bool;

		[[nodiscard]] auto SetValue(std::string_view value) const -> bool;
		auto SelectAll() const -> void;
		auto SetSelection(uint32_t anchor, uint32_t active) const -> void;

		[[nodiscard]] auto Display() const -> std::string;
		[[nodiscard]] auto DisplaySelection() const
			-> std::pair<uint32_t, uint32_t>;
		[[nodiscard]] auto DisplayCaret() const -> uint32_t;
		[[nodiscard]] auto IsComposing() const -> bool;
		auto Focus() const -> void;
		auto Blur() const -> void;

		[[nodiscard]] auto CaretRect() const -> Rectangle;

		[[nodiscard]] auto CaretRectAt(uint32_t modelOffset) const -> Rectangle;

		struct Access
		{
			static void Bind(
				const EditableController& controller,
				Handle<EditableTextState> state
			)
			{
				controller._link->State = std::move(state);
			}

			static auto HandleOf(const EditableController& controller)
				-> Handle<EditableTextState>
			{
				return controller._link->State;
			}
		};

	private:
		std::shared_ptr<Link> _link = std::make_shared<Link>();
	};

	struct EditableText
	{
		EventView Events;
		EditableTextView View;
		std::string Value;
		EditableController Controller;
	};

	auto useEditableText(const EditableTextOptions& options) -> EditableText;
}
