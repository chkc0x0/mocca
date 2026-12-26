#pragma once
#include "Length.h"
#include "StyleValue.h"
#include "utils/Color.h"

namespace mocca::styles
{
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

	inline auto in(float value) -> Length
	{
		return {LengthUnit::Inches, value};
	}

	inline auto cm(float value) -> Length
	{
		return {LengthUnit::Centimeters, value};
	}

	inline auto mm(float value) -> Length
	{
		return {LengthUnit::Millimeters, value};
	}

	inline auto q(float value) -> Length
	{
		return {LengthUnit::QuarterMillimeters, value};
	}

	inline auto pt(float value) -> Length
	{
		return {LengthUnit::Points, value};
	}

	inline auto pc(float value) -> Length
	{
		return {LengthUnit::Picas, value};
	}

	inline auto ex(float value) -> Length
	{
		return {LengthUnit::Ex, value};
	}

	inline auto cap(float value) -> Length
	{
		return {LengthUnit::Cap, value};
	}

	inline auto ch(float value) -> Length
	{
		return {LengthUnit::Ch, value};
	}

	inline auto ic(float value) -> Length
	{
		return {LengthUnit::Ic, value};
	}

	inline auto lh(float value) -> Length
	{
		return {LengthUnit::Lh, value};
	}

	inline auto rex(float value) -> Length
	{
		return {LengthUnit::Rex, value};
	}

	inline auto rcap(float value) -> Length
	{
		return {LengthUnit::Rcap, value};
	}

	inline auto rch(float value) -> Length
	{
		return {LengthUnit::Rch, value};
	}

	inline auto ric(float value) -> Length
	{
		return {LengthUnit::Ric, value};
	}

	inline auto rlh(float value) -> Length
	{
		return {LengthUnit::Rlh, value};
	}

	inline auto vw(float value) -> Length
	{
		return {LengthUnit::Vw, value};
	}

	inline auto vh(float value) -> Length
	{
		return {LengthUnit::Vh, value};
	}

	inline auto vmin(float value) -> Length
	{
		return {LengthUnit::Vmin, value};
	}

	inline auto vmax(float value) -> Length
	{
		return {LengthUnit::Vmax, value};
	}

	inline auto vi(float value) -> Length
	{
		return {LengthUnit::Vi, value};
	}

	inline auto vb(float value) -> Length
	{
		return {LengthUnit::Vb, value};
	}

	inline auto svw(float value) -> Length
	{
		return {LengthUnit::Svw, value};
	}

	inline auto svh(float value) -> Length
	{
		return {LengthUnit::Svh, value};
	}

	inline auto svmin(float value) -> Length
	{
		return {LengthUnit::Svmin, value};
	}

	inline auto svmax(float value) -> Length
	{
		return {LengthUnit::Svmax, value};
	}

	inline auto svi(float value) -> Length
	{
		return {LengthUnit::Svi, value};
	}

	inline auto svb(float value) -> Length
	{
		return {LengthUnit::Svb, value};
	}

	inline auto lvw(float value) -> Length
	{
		return {LengthUnit::Lvw, value};
	}

	inline auto lvh(float value) -> Length
	{
		return {LengthUnit::Lvh, value};
	}

	inline auto lvmin(float value) -> Length
	{
		return {LengthUnit::Lvmin, value};
	}

	inline auto lvmax(float value) -> Length
	{
		return {LengthUnit::Lvmax, value};
	}

	inline auto lvi(float value) -> Length
	{
		return {LengthUnit::Lvi, value};
	}

	inline auto lvb(float value) -> Length
	{
		return {LengthUnit::Lvb, value};
	}

	inline auto dvw(float value) -> Length
	{
		return {LengthUnit::Dvw, value};
	}

	inline auto dvh(float value) -> Length
	{
		return {LengthUnit::Dvh, value};
	}

	inline auto dvmin(float value) -> Length
	{
		return {LengthUnit::Dvmin, value};
	}

	inline auto dvmax(float value) -> Length
	{
		return {LengthUnit::Dvmax, value};
	}

	inline auto dvi(float value) -> Length
	{
		return {LengthUnit::Dvi, value};
	}

	inline auto dvb(float value) -> Length
	{
		return {LengthUnit::Dvb, value};
	}

	inline auto cqw(float value) -> Length
	{
		return {LengthUnit::Cqw, value};
	}

	inline auto cqh(float value) -> Length
	{
		return {LengthUnit::Cqh, value};
	}

	inline auto cqi(float value) -> Length
	{
		return {LengthUnit::Cqi, value};
	}

	inline auto cqb(float value) -> Length
	{
		return {LengthUnit::Cqb, value};
	}

	inline auto cqmin(float value) -> Length
	{
		return {LengthUnit::Cqmin, value};
	}

	inline auto cqmax(float value) -> Length
	{
		return {LengthUnit::Cqmax, value};
	}
}
