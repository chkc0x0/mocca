#pragma once
#include "StyleSet.h"
#include "StyleProperty.h"
#include "StyleValue.h"
#include "StyleEntry.h"
#include "Length.h"
#include "input/InputTypes.h"
#include "utils/Color.h"
#include <cstdint>
#include <span>

namespace mocca::styles
{
	namespace detail
	{
		struct UnitContext;
	}

	enum class PropertyUnitKind : char
	{
		None,
		Layout,
		FontSize,
		OwnFontMetric,
		PaintBox,
		Transform,
	};

	using StyleId = std::uint32_t;

	inline constexpr StyleId DefaultStyleId = 0;

	template <StyleProperty T> struct PropTraits
	{
	};

	template <StyleProperty P> inline constexpr bool ClampsInterpolation = true;

	template <>
	inline constexpr bool ClampsInterpolation<StyleProperty::Left> = false;
	template <>
	inline constexpr bool ClampsInterpolation<StyleProperty::Right> = false;
	template <>
	inline constexpr bool ClampsInterpolation<StyleProperty::Top> = false;
	template <>
	inline constexpr bool ClampsInterpolation<StyleProperty::Bottom> = false;

	class ComputedStyle
	{
	public:
#undef mc_styleProperty
#define mc_styleProperty(name, type, inh, initial, ...) type name = initial;
		struct LayoutSizingProps
		{
			mc_layoutSizingProps

				auto
				operator==(const LayoutSizingProps& b) const -> bool;
		} LayoutSizing;

		struct LayoutSpacingProps
		{
			mc_layoutSpacingProps

				auto
				operator==(const LayoutSpacingProps& b) const -> bool;
		} LayoutSpacing;

		struct LayoutFlexProps
		{
			mc_layoutFlexProps

				auto
				operator==(const LayoutFlexProps& b) const -> bool;
		} LayoutFlex;

		struct LayoutPositionProps
		{
			mc_layoutPosProps

				auto
				operator==(const LayoutPositionProps& b) const -> bool;
		} LayoutPosition;

		struct RenderProps
		{
			mc_renderPropertiesReset

				auto
				operator==(const RenderProps& b) const -> bool;
		} Render;

		struct TransformProps
		{
			mc_transformProperties

				auto
				operator==(const TransformProps& b) const -> bool;
		} Transform;

		// maybe switch to per category later
		// if it's a problem
		struct InheritedProps
		{
			mc_inheritProperties

				auto
				operator==(const InheritedProps& b) const -> bool;
		} Inherited;
#undef mc_styleProperty

		void Apply(const StyleEntry& e, const ComputedStyle& parent);
		static auto Cascade(const StyleSet& s, const ComputedStyle& parent)
			-> ComputedStyle;

		static auto Cascade(
			std::span<const StyleEntry> entries,
			const ComputedStyle& parent
		) -> ComputedStyle;

		static auto Cascade(
			const StyleSet& s,
			const ComputedStyle& parent,
			const detail::UnitContext& context
		) -> ComputedStyle;

		static auto Cascade(
			std::span<const StyleEntry> entries,
			const ComputedStyle& parent,
			const detail::UnitContext& context
		) -> ComputedStyle;

		static auto CascadeWithFontSize(
			std::span<const StyleEntry> entries,
			const ComputedStyle& parent,
			const detail::UnitContext& context,
			float fontSize
		) -> ComputedStyle;

		void RefreshRelativeUnits(
			const ComputedStyle& resolved,
			std::span<const StyleProperty> skip
		);

		template <StyleProperty P>
		[[nodiscard]] auto Get() const -> const PropTraits<P>::Value&;

		template <StyleProperty P> void Set(const PropTraits<P>::Value& value)
		{
			_ref<P>() = value;
		}

		void Blend(
			StyleProperty prop,
			const StyleEntry& from,
			const StyleEntry& goal,
			float t
		);

		static auto ChangedGroups(
			const ComputedStyle& a,
			const ComputedStyle& b
		) -> std::uint8_t;

		[[nodiscard]] auto operator==(const ComputedStyle& b) const -> bool;

	private:
		template <StyleProperty P> auto _ref() -> PropTraits<P>::Value&;
	};

#undef mc_styleProperty
#define mc_cat_(a, b) a##b
#define mc_cat(a, b) mc_cat_(a, b)
#define mc_styleProperty(name, type, inherits, initial, unitKind)              \
	template <> struct PropTraits<StyleProperty::name>                         \
	{                                                                          \
		using Value = type;                                                    \
		static constexpr bool Inherits = inherits;                             \
		static constexpr auto Initial() -> Value                               \
		{                                                                      \
			return initial;                                                    \
		}                                                                      \
		static constexpr PropertyUnitKind UnitKind = unitKind;                 \
		static constexpr StylePropertyGroup Group =                            \
			StylePropertyGroup::mc_styleGroup;                                 \
		static constexpr auto Handle = &ComputedStyle::mc_styleGroup;          \
		static constexpr auto Field =                                          \
			&ComputedStyle::mc_cat(mc_styleGroup, Props)::name;                \
	};
#define mc_styleGroup LayoutSizing
	mc_layoutSizingProps
#undef mc_styleGroup
#define mc_styleGroup LayoutSpacing
		mc_layoutSpacingProps
#undef mc_styleGroup
#define mc_styleGroup LayoutFlex
			mc_layoutFlexProps
#undef mc_styleGroup
#define mc_styleGroup LayoutPosition
				mc_layoutPosProps
#undef mc_styleGroup
#define mc_styleGroup Render
					mc_renderPropertiesReset
#undef mc_styleGroup
#define mc_styleGroup Inherited
						mc_inheritProperties
#undef mc_styleGroup
#define mc_styleGroup Transform
							mc_transformProperties
#undef mc_styleGroup
#undef mc_styleProperty
#undef mc_cat_
#undef mc_cat

		template <StyleProperty P>
		constexpr auto propertyUnitKindOf() -> PropertyUnitKind
	{
		return PropTraits<P>::UnitKind;
	}

	template <StyleProperty P> constexpr auto propertyHasLength() -> bool
	{
		return PropTraits<P>::UnitKind != PropertyUnitKind::None;
	}

	template <StyleProperty P>
	auto ComputedStyle::Get() const -> const PropTraits<P>::Value&
	{
		using L = PropTraits<P>;
		return (this->*L::Handle).*L::Field;
	}

	template <StyleProperty P>
	auto ComputedStyle::_ref() -> PropTraits<P>::Value&
	{
		using L = PropTraits<P>;
		return (this->*L::Handle).*L::Field;
	}
}
