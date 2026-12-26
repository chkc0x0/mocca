#pragma once
#include "ComputedStyle.h"
#include "Length.h"
#include "StyleValue.h"
#include <type_traits>
#include <variant>

namespace mocca::styles::detail
{
	enum class PropertyUnitKind : char
	{
		None,
		Layout,
		FontSize,
		OwnFontMetric,
		PaintBox,
		Transform,
	};

	template <typename T> struct ValueHasLength : std::false_type
	{
	};

	template <> struct ValueHasLength<Length> : std::true_type
	{
	};

	template <> struct ValueHasLength<Vector2Length> : std::true_type
	{
	};

	template <> struct ValueHasLength<LineHeightType> : std::true_type
	{
	};

	template <typename T>
	struct ValueHasLength<std::variant<T, uint8_t>> : ValueHasLength<T>
	{
	};

	template <StyleProperty P> constexpr auto propertyHasLength() -> bool
	{
		return ValueHasLength<typename PropTraits<P>::Value>::value;
	}

	template <StyleProperty P>
	constexpr auto propertyUnitKindOf() -> PropertyUnitKind
	{
		using V = PropTraits<P>::Value;

		if constexpr (P == StyleProperty::FontSize)
		{
			return PropertyUnitKind::FontSize;
		}
		else if constexpr (
			P == StyleProperty::LineHeight ||
			P == StyleProperty::LetterSpacing || P == StyleProperty::WordSpacing
		)
		{
			return PropertyUnitKind::OwnFontMetric;
		}
		else if constexpr (
			P == StyleProperty::Translate || P == StyleProperty::TransformOrigin
		)
		{
			return PropertyUnitKind::Transform;
		}
		else if constexpr (
			P == StyleProperty::BorderRadiusTopLeft ||
			P == StyleProperty::BorderRadiusTopRight ||
			P == StyleProperty::BorderRadiusBottomLeft ||
			P == StyleProperty::BorderRadiusBottomRight ||
			P == StyleProperty::OutlineWidth ||
			P == StyleProperty::OutlineOffset ||
			P == StyleProperty::BorderTop || P == StyleProperty::BorderRight ||
			P == StyleProperty::BorderBottom ||
			P == StyleProperty::BorderLeft || P == StyleProperty::StrokeWidth
		)
		{
			return PropertyUnitKind::PaintBox;
		}
		else if constexpr (ValueHasLength<V>::value)
		{
			return PropertyUnitKind::Layout;
		}
		else
		{
			return PropertyUnitKind::None;
		}
	}
}
