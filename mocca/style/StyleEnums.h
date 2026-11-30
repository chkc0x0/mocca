#pragma once

#include "utils/Math.h"
namespace mocca::styles
{
	enum class StyleKeyword : char
	{
		Unset,
		Inherit,
		Initial,
	};

	enum class Alignment : char
	{
		FlexStart,
		Center,
		FlexEnd,
		Stretch,
		Baseline,
		SpaceBetween,
		SpaceAround,
		SpaceEvenly,
		Start,
		End,
	};

	enum class DisplayType : char
	{
		Flex,
		None,
		Contents,
		Grid,
	};

	enum class FlexDirections : char
	{
		Column,
		ColumnReverse,
		Row,
		RowReverse,
	};

	enum class WrappingType : char
	{
		None,
		Wrap,
		WrapReverse,
	};

	enum class Justification : char
	{
		FlexStart,
		Center,
		FlexEnd,
		SpaceBetween,
		SpaceAround,
		SpaceEvenly,
		Stretch,
		Start,
		End,
	};

	enum class LayoutDirections : char
	{
		LTR,
		RTL,
	};

	enum class OverflowType : char
	{
		Visible,
		Hidden,
		Scroll,
	};

	enum class TextAlignment : char
	{
		Start,
		End,
		Left,
		Right,
		Center,
		Justify,
		MatchParent,
	};

	enum class FontStyleEnum : char
	{
		Normal,
		Italic,
		Oblique,
	};

	enum class PositionType : char
	{
		Static,
		Relative,
		Absolute,
	};

	struct FontStyleType
	{
		FontStyleEnum Style;
		float Angle = 0;

		FontStyleType() = default;
		FontStyleType(FontStyleEnum style) : Style(style) {};
		FontStyleType(FontStyleEnum style, float angle)
			: Style(style), Angle(angle) {};

		auto operator==(const FontStyleType& b) const -> bool = default;
	};

	enum class TransformOrderType : char
	{
		TRS,
		TSR,
		RTS,
		RST,
		STR,
		SRT,
	};

	enum class VisibilityType : char
	{
		Visible,
		Hidden,
	};

	enum class PointerEventsType : char
	{
		Auto,
		None,
	};

	constexpr auto alignOffset(
		styles::Alignment align,
		float container,
		float item,
		LayoutDirections direction
	) -> float
	{
		float free = container - item;

		switch (align)
		{
		case styles::Alignment::Center:
			return free * 0.5F;

		case styles::Alignment::FlexEnd:
			return free;

		case styles::Alignment::Start:
			return direction == LayoutDirections::RTL ? free : 0.0F;

		case styles::Alignment::End:
			return direction == LayoutDirections::RTL ? 0.0F : free;

		default:
			return 0.0F;
		}
	}

	enum class Orientation : char
	{
		Horizontal,
		Vertical,
	};
	
	constexpr auto mainExtent(Orientation orientation, const Vector2& size) -> float
	{
		return orientation == Orientation::Horizontal ? size.X : size.Y;
	}

	constexpr auto crossExtent(Orientation orientation, const Vector2& size) -> float
	{
		return orientation == Orientation::Horizontal ? size.X : size.Y;
	}
}
