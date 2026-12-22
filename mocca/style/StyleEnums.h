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

	enum class FontWeightKeyword : char
	{
		Bolder,
		Lighter,
	};

	inline constexpr FontWeightKeyword Bolder = FontWeightKeyword::Bolder;
	inline constexpr FontWeightKeyword Lighter = FontWeightKeyword::Lighter;

	struct FontWeightType
	{
		float Value = 400.0F;
		FontWeightKeyword Keyword = FontWeightKeyword::Bolder;
		bool Relative = false;

		FontWeightType() = default;
		FontWeightType(float value) : Value(value)
		{
		}
		FontWeightType(FontWeightKeyword keyword)
			: Keyword(keyword), Relative(true)
		{
		}

		auto operator==(const FontWeightType& b) const -> bool = default;
	};

	constexpr auto
	relativeFontWeight(float inherited, FontWeightKeyword keyword) -> float
	{
		if (keyword == FontWeightKeyword::Bolder)
		{
			if (inherited < 350.0F)
			{
				return 400.0F;
			}
			if (inherited < 550.0F)
			{
				return 700.0F;
			}
			if (inherited < 900.0F)
			{
				return 900.0F;
			}
			return inherited;
		}

		if (inherited < 550.0F)
		{
			return 100.0F;
		}
		if (inherited < 750.0F)
		{
			return 400.0F;
		}
		return 700.0F;
	}

	constexpr auto clampFontWeight(float weight) -> float
	{
		return weight < 1.0F ? 1.0F : (weight > 1000.0F ? 1000.0F : weight);
	}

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
		WheelPass,
	};

	enum class StrokeCapType : char
	{
		Butt,
		Round,
		Square,
	};

	enum class StrokeJoinType : char
	{
		Miter,
		Round,
		Bevel,
	};

	enum class FillRuleType : char
	{
		NonZero,
		EvenOdd,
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

	constexpr auto mainExtent(Orientation orientation, const Vector2& size)
		-> float
	{
		return orientation == Orientation::Horizontal ? size.X : size.Y;
	}

	constexpr auto crossExtent(Orientation orientation, const Vector2& size)
		-> float
	{
		return orientation == Orientation::Horizontal ? size.X : size.Y;
	}
}
