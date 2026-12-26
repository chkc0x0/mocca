#pragma once
#include "core/Identifiers.h"
#include <cstdint>
#include <functional>

namespace mocca::styles
{
	inline constexpr float RootFontSize = 16.0F;

	struct Length;

	enum class LengthUnit : char
	{
		Pixels,
		Percent,
		Em,
		Rem,

		Inches,
		Centimeters,
		Millimeters,
		QuarterMillimeters,
		Points,
		Picas,

		Ex,
		Cap,
		Ch,
		Ic,
		Lh,
		Rex,
		Rcap,
		Rch,
		Ric,
		Rlh,

		Vw,
		Vh,
		Vmin,
		Vmax,
		Vi,
		Vb,
		Svw,
		Svh,
		Svmin,
		Svmax,
		Svi,
		Svb,
		Lvw,
		Lvh,
		Lvmin,
		Lvmax,
		Lvi,
		Lvb,
		Dvw,
		Dvh,
		Dvmin,
		Dvmax,
		Dvi,
		Dvb,

		Cqw,
		Cqh,
		Cqi,
		Cqb,
		Cqmin,
		Cqmax,
	};

	namespace detail
	{
		constexpr auto isAbsoluteUnit(LengthUnit unit) -> bool
		{
			switch (unit)
			{
			case LengthUnit::Pixels:
			case LengthUnit::Inches:
			case LengthUnit::Centimeters:
			case LengthUnit::Millimeters:
			case LengthUnit::QuarterMillimeters:
			case LengthUnit::Points:
			case LengthUnit::Picas:
				return true;
			default:
				return false;
			}
		}

		constexpr auto isFontRelativeUnit(LengthUnit unit) -> bool
		{
			switch (unit)
			{
			case LengthUnit::Em:
			case LengthUnit::Ex:
			case LengthUnit::Cap:
			case LengthUnit::Ch:
			case LengthUnit::Ic:
			case LengthUnit::Lh:
			case LengthUnit::Rem:
			case LengthUnit::Rex:
			case LengthUnit::Rcap:
			case LengthUnit::Rch:
			case LengthUnit::Ric:
			case LengthUnit::Rlh:
				return true;
			default:
				return false;
			}
		}

		constexpr auto isRootRelativeUnit(LengthUnit unit) -> bool
		{
			switch (unit)
			{
			case LengthUnit::Rem:
			case LengthUnit::Rex:
			case LengthUnit::Rcap:
			case LengthUnit::Rch:
			case LengthUnit::Ric:
			case LengthUnit::Rlh:
				return true;
			default:
				return false;
			}
		}

		constexpr auto isViewportUnit(LengthUnit unit) -> bool
		{
			switch (unit)
			{
			case LengthUnit::Vw:
			case LengthUnit::Vh:
			case LengthUnit::Vmin:
			case LengthUnit::Vmax:
			case LengthUnit::Vi:
			case LengthUnit::Vb:
			case LengthUnit::Svw:
			case LengthUnit::Svh:
			case LengthUnit::Svmin:
			case LengthUnit::Svmax:
			case LengthUnit::Svi:
			case LengthUnit::Svb:
			case LengthUnit::Lvw:
			case LengthUnit::Lvh:
			case LengthUnit::Lvmin:
			case LengthUnit::Lvmax:
			case LengthUnit::Lvi:
			case LengthUnit::Lvb:
			case LengthUnit::Dvw:
			case LengthUnit::Dvh:
			case LengthUnit::Dvmin:
			case LengthUnit::Dvmax:
			case LengthUnit::Dvi:
			case LengthUnit::Dvb:
				return true;
			default:
				return false;
			}
		}

		constexpr auto isContainerUnit(LengthUnit unit) -> bool
		{
			switch (unit)
			{
			case LengthUnit::Cqw:
			case LengthUnit::Cqh:
			case LengthUnit::Cqi:
			case LengthUnit::Cqb:
			case LengthUnit::Cqmin:
			case LengthUnit::Cqmax:
				return true;
			default:
				return false;
			}
		}

		constexpr auto isRelativeUnit(LengthUnit unit) -> bool
		{
			return unit == LengthUnit::Percent || isFontRelativeUnit(unit) ||
				   isViewportUnit(unit) || isContainerUnit(unit);
		}

		constexpr auto absoluteUnitScale(LengthUnit unit) -> float
		{
			switch (unit)
			{
			case LengthUnit::Pixels:
				return 1.0F;
			case LengthUnit::Inches:
				return 96.0F;
			case LengthUnit::Centimeters:
				return 96.0F / 2.54F;
			case LengthUnit::Millimeters:
				return 96.0F / 25.4F;
			case LengthUnit::QuarterMillimeters:
				return 96.0F / 101.6F;
			case LengthUnit::Points:
				return 96.0F / 72.0F;
			case LengthUnit::Picas:
				return 16.0F;
			default:
				return 1.0F;
			}
		}
	}

	struct Length
	{
	public:
		LengthUnit Unit{};
		float Value{0};

		constexpr Length() = default;
		constexpr Length(float pixels) : Value(pixels) {};
		constexpr Length(LengthUnit unit, float value)
			: Unit(unit), Value(value) {};

		constexpr auto operator==(const Length&) const -> bool = default;
	};

	namespace detail
	{
		constexpr auto normalizeAbsolute(LengthUnit unit, float value) -> Length
		{
			if (!isAbsoluteUnit(unit) || unit == LengthUnit::Pixels)
			{
				return {unit, value};
			}
	
			return {LengthUnit::Pixels, value * absoluteUnitScale(unit)};
		}
	
		constexpr auto normalizeAbsolute(const Length& length) -> Length
		{
			return normalizeAbsolute(length.Unit, length.Value);
		}
	}

	struct Vector2Length
	{
		Length X;
		Length Y;

		constexpr auto operator==(const Vector2Length&) const -> bool = default;
	};
}

namespace std
{
	template <> struct hash<mocca::styles::Vector2Length>
	{
		auto operator()(const mocca::styles::Vector2Length& v) const noexcept
			-> size_t
		{
			size_t h = std::hash<float>{}(v.X.Value);
			mocca::detail::hashCombine(
				h,
				std::hash<uint8_t>{}(static_cast<uint8_t>(v.X.Unit))
			);
			mocca::detail::hashCombine(h, std::hash<float>{}(v.Y.Value));
			mocca::detail::hashCombine(
				h,
				std::hash<uint8_t>{}(static_cast<uint8_t>(v.Y.Unit))
			);
			return h;
		}
	};
}
