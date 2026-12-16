#pragma once
#include "Length.h"
#include "StyleValue.h"
#include "utils/Color.h"

namespace mocca::styles
{
	inline constexpr float RootFontSize = 16.0F;

	inline auto
	resolveColor(const EnumValue<Color>& value, const Color& current) -> Color
	{
		const auto* color = std::get_if<Color>(&value);
		return color != nullptr ? *color : current;
	}

	inline auto px(float value) -> Length
	{
		return {value};
	}

	inline auto percent(float value) -> Length
	{
		return {LengthUnit::Percent, value};
	}

	inline auto em(float value) -> Length
	{
		return {LengthUnit::Em, value};
	}

	inline auto rem(float value) -> Length
	{
		return {LengthUnit::Rem, value};
	}
}
