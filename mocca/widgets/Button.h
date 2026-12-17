#pragma once
#include "Component.h"

namespace mocca::widgets
{
	struct ButtonProps
	{
	public:
		mc_baseComponentProps;

		bool Disabled = false;
		std::function<void(PointerEvent&)> OnPress;

		mc_childComponentProps;
	};

	mc_defineComponentHead(Button, ButtonProps)
	{
		using Component<Button_t, ButtonProps>::operator();
		
		auto operator()(
			const std::string& text,
			std::function<void(PointerEvent&)> cb
		) const->Element;
		
		mc_defineComponentBody(Button, ButtonProps);
	};

	inline constexpr Button_t Button{};
}
