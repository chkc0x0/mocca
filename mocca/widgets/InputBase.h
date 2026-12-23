#pragma once
#include "Component.h"
#include "behaviors/Editable.h"
#include "text/TextEditor.h"
#include <optional>

namespace mocca::widgets
{
	struct InputBaseProps
	{
	public:
		mc_baseComponentProps;

		std::optional<std::string> Value;
		std::string DefaultValue;
		std::function<void(const std::string&)> OnValueChange;
		EventView Events;

		std::string Placeholder;
		bool ReadOnly = false;
		bool Disabled = false;
		bool Multiline = false;
		bool AutoFocus = false;

		bool Blink = true;
		mtext::ObscureMode Obscure = mtext::ObscureMode::None;
		
		float BlinkPeriodMs = 500.0F;
		int MaxGraphemes = -1;

		behaviors::input::EditableController Controller;

		styles::StyleList CaretStyle;
		styles::StyleList SelectionStyle;
		styles::StyleList CompositionStyle;

		mc_childComponentProps;
	};

	mc_defineComponentHead(InputBase, InputBaseProps)
	{
		mc_defineComponentBody(InputBase, InputBaseProps);

		static auto PartsOf(
			const behaviors::input::EditableTextView& view,
			bool caretVisible,
			const styles::StyleList& selection,
			const styles::StyleList& caret,
			const styles::StyleList& comp
		) -> std::vector<Part>;
	};

	inline constexpr InputBase_t InputBase{};
}
