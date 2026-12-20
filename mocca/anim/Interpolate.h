#pragma once
#include "style/Length.h"
#include "style/StyleValue.h"
#include "utils/Color.h"
#include "utils/Math.h"
#include <algorithm>
#include <type_traits>
#include <variant>

namespace mocca::anim
{
	inline auto lerp(float a, float b, float t) -> float
	{
		return a + ((b - a) * t);
	}

	inline auto lerp(const Color& a, const Color& b, float t) -> Color
	{
		float clamped = std::clamp(t, 0.0F, 1.0F);

		auto withAlpha8 = [](const Color& color, float alpha8) -> Color
		{ return color.WithAlpha8(static_cast<uint8_t>(alpha8 + 0.5F)); };

		if (a.A == 0 && b.A != 0)
		{
			if (clamped <= 0.0F)
			{
				return a;
			}
			if (clamped >= 1.0F)
			{
				return b;
			}
			return withAlpha8(b, clamped * static_cast<float>(b.A));
		}

		if (b.A == 0 && a.A != 0)
		{
			if (clamped <= 0.0F)
			{
				return a;
			}
			if (clamped >= 1.0F)
			{
				return b;
			}
			return withAlpha8(a, (1.0F - clamped) * static_cast<float>(a.A));
		}

		return Color::MixOklab(a, b, clamped);
	}

	inline auto lerp(const styles::Length& a, const styles::Length& b, float t)
		-> styles::Length
	{
		float value = a.Value + ((b.Value - a.Value) * t);
		return {a.Unit, value < 0.0F ? 0.0F : value};
	}

	inline auto
	lerpUnclamped(const styles::Length& a, const styles::Length& b, float t)
		-> styles::Length
	{
		return {a.Unit, a.Value + ((b.Value - a.Value) * t)};
	}

	inline auto lerpEnumLength(
		const styles::EnumValue<styles::Length>& a,
		const styles::EnumValue<styles::Length>& b,
		float t,
		bool clamp
	) -> styles::EnumValue<styles::Length>
	{
		if (a.index() != b.index())
		{
			return t < 0.5F ? a : b;
		}

		const auto* aLength = std::get_if<styles::Length>(&a);
		if (aLength == nullptr)
		{
			return t < 0.5F ? a : b;
		}

		const auto& bLength = std::get<styles::Length>(b);
		if (aLength->Unit != bLength.Unit)
		{
			return t < 0.5F ? a : b;
		}

		float value = aLength->Value + ((bLength.Value - aLength->Value) * t);
		if (clamp && value < 0.0F)
		{
			value = 0.0F;
		}
		return styles::Length{aLength->Unit, value};
	}

	inline auto lerp(
		const styles::EnumValue<styles::Length>& a,
		const styles::EnumValue<styles::Length>& b,
		float t
	) -> styles::EnumValue<styles::Length>
	{
		return lerpEnumLength(a, b, t, true);
	}

	inline auto lerpUnclamped(
		const styles::EnumValue<styles::Length>& a,
		const styles::EnumValue<styles::Length>& b,
		float t
	) -> styles::EnumValue<styles::Length>
	{
		return lerpEnumLength(a, b, t, false);
	}

	inline auto lerpEnumColor(
		const styles::EnumValue<Color>& a,
		const styles::EnumValue<Color>& b,
		float t
	) -> styles::EnumValue<Color>
	{
		if (a.index() != b.index())
		{
			return t < 0.5F ? a : b;
		}

		const auto* from = std::get_if<Color>(&a);
		if (from == nullptr)
		{
			return a;
		}

		return lerp(*from, std::get<Color>(b), t);
	}

	inline auto lerp(
		const styles::EnumValue<Color>& a,
		const styles::EnumValue<Color>& b,
		float t
	) -> styles::EnumValue<Color>
	{
		return lerpEnumColor(a, b, t);
	}

	inline auto lerp(const Vector2& a, const Vector2& b, float t) -> Vector2
	{
		return {
			.X = a.X + ((b.X - a.X) * t),
			.Y = a.Y + ((b.Y - a.Y) * t),
		};
	}

	inline auto lerp(
		const styles::Length& a,
		const styles::Length& b,
		float t,
		bool& discrete
	) -> styles::Length
	{
		if (a.Unit != b.Unit)
		{
			discrete = true;
			return t < 0.5F ? a : b;
		}

		return styles::Length{
			a.Unit,
			a.Value + ((b.Value - a.Value) * t),
		};
	}

	inline auto lerp(
		const styles::Vector2Length& a,
		const styles::Vector2Length& b,
		float t
	) -> styles::Vector2Length
	{
		bool discrete = false;
		styles::Vector2Length result{
			.X = lerp(a.X, b.X, t, discrete),
			.Y = lerp(a.Y, b.Y, t, discrete),
		};

		if (discrete)
		{
			return t < 0.5F ? a : b;
		}

		return result;
	}

	inline auto delta(float from, float to) -> float
	{
		return to - from;
	}

	inline auto delta(const Color& from, const Color& to) -> float
	{
		return (static_cast<float>(to.R) + static_cast<float>(to.G) +
				static_cast<float>(to.B) + static_cast<float>(to.A)) -
			   (static_cast<float>(from.R) + static_cast<float>(from.G) +
				static_cast<float>(from.B) + static_cast<float>(from.A));
	}

	inline auto delta(const styles::Length& from, const styles::Length& to)
		-> float
	{
		if (from.Unit != to.Unit)
		{
			return 0.0F;
		}
		return to.Value - from.Value;
	}

	inline auto delta(const Vector2& from, const Vector2& to) -> float
	{
		float dx = to.X - from.X;
		float dy = to.Y - from.Y;
		return std::abs(dx) >= std::abs(dy) ? dx : dy;
	}

	inline auto delta(
		const styles::Vector2Length& from,
		const styles::Vector2Length& to
	) -> float
	{
		float dx = from.X.Unit == to.X.Unit ? to.X.Value - from.X.Value : 0.0F;
		float dy = from.Y.Unit == to.Y.Unit ? to.Y.Value - from.Y.Value : 0.0F;
		return std::abs(dx) >= std::abs(dy) ? dx : dy;
	}

	template <typename T>
	inline auto
	delta(const styles::EnumValue<T>& from, const styles::EnumValue<T>& to)
		-> float
	{
		if (from.index() != to.index())
		{
			return 0.0F;
		}
		const auto* fromValue = std::get_if<T>(&from);
		if (fromValue == nullptr)
		{
			return 0.0F;
		}
		return delta(*fromValue, std::get<T>(to));
	}

	template <typename T>
	inline auto delta(const T& /* */, const T& /* */) -> float
	{
		return 0.0F;
	}

	template <typename T>
	inline constexpr bool IsInterpolatable =
		std::is_same_v<T, float> || std::is_same_v<T, Color> ||
		std::is_same_v<T, Vector2> || std::is_same_v<T, styles::Length> ||
		std::is_same_v<T, styles::Vector2Length> ||
		std::is_same_v<T, styles::EnumValue<styles::Length>> ||
		std::is_same_v<T, styles::EnumValue<Color>>;

	template <typename T> auto interpolate(const T& a, const T& b, float t) -> T
	{
		if constexpr (IsInterpolatable<T>)
		{
			return lerp(a, b, t);
		}
		else
		{
			return t < 0.5F ? a : b;
		}
	}

	template <typename T>
	auto interpolateUnclamped(const T& a, const T& b, float t) -> T
	{
		if constexpr (IsInterpolatable<T>)
		{
			if constexpr (requires { lerpUnclamped(a, b, t); })
			{
				return lerpUnclamped(a, b, t);
			}
			else
			{
				return lerp(a, b, t);
			}
		}
		else
		{
			return t < 0.5F ? a : b;
		}
	}
}
