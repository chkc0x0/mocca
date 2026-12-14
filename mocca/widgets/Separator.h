#pragma once
#include "Component.h"

namespace mocca::widgets
{
	struct SeparatorProps
	{
		mc_baseComponentProps;
		bool Vertical = false;
		bool Decorative = false;
	};

	mc_defineComponentHead(Separator, SeparatorProps)
	{
		using Component<Separator_t, SeparatorProps>::operator();

		auto operator()() const->Element
		{
			return (*this)({});
		}

		mc_defineComponentBody(Separator, SeparatorProps);
	};

	inline constexpr Separator_t Separator{};
}
