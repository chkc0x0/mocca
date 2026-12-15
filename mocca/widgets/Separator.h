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

	mc_defineComponent(Separator, SeparatorProps);
}
