#pragma once
#include "Component.h"
#include "behaviors/Editable.h"

namespace mocca::widgets
{
	struct InputProps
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

		int Size = 20;
		int MaxGraphemes = -1;

		behaviors::input::EditableController Controller;

		mc_childComponentProps;
	};

	mc_defineComponent(Input, InputProps);
}
