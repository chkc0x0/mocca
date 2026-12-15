#pragma once
#include "widgets/Component.h"

namespace mocca::widgets
{
	enum class ScrollAreaType : char
	{
		Hover,
		Scroll,
		Auto,
		Always,
	};

	enum class ScrollbarOrientation : char
	{
		Vertical,
		Horizontal,
	};

	struct ScrollAreaProps
	{
		mc_baseComponentProps;

		ScrollAreaType Type = ScrollAreaType::Hover;
		float ScrollHideDelay = 600.0F;

		mc_childComponentProps;
	};

	struct ScrollbarProps
	{
		mc_baseComponentProps;

		ScrollbarOrientation Orientation = ScrollbarOrientation::Vertical;

		mc_childComponentProps;
	};

	mc_defineComponentHead(ScrollArea, ScrollAreaProps)
	{
		mc_defineComponentNested(Viewport, ChildComponentProps);
		mc_defineComponentNested(Content, ChildComponentProps);
		mc_defineComponentNested(Scrollbar, ScrollbarProps);
		mc_defineComponentNested(Thumb, BaseComponentProps);

		mc_defineComponentBody(ScrollArea, ScrollAreaProps);
	};

	inline constexpr ScrollArea_t ScrollArea{};
}
