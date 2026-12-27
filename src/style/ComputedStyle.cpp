#include "style/ComputedStyle.h"
#include "core/Logger.h"
#include "anim/Interpolate.h"
#include "style/StyleHelpers.h"
#include "style/UnitContext.h"
#include "text/TextShaper.h"
#include "utils/ScopedProfiler.h"
#include <cmath>
#include <variant>

namespace mocca::styles
{
	void resolveMetricValue(
		Length& value,
		const detail::UnitContext& ctx,
		detail::PercentMode mode,
		float percentBasis
	)
	{
		value = detail::resolveLength(value, ctx, percentBasis, mode);
	}

	void resolveMetricValue(
		EnumValue<Length>& value,
		const detail::UnitContext& ctx,
		detail::PercentMode mode,
		float percentBasis
	)
	{
		if (auto* l = std::get_if<Length>(&value))
		{
			*l = detail::resolveLength(*l, ctx, percentBasis, mode);
		}
	}

	void resolveMetricValue(
		LineHeightType& value,
		const detail::UnitContext& ctx,
		detail::PercentMode mode,
		float percentBasis
	)
	{
		if (auto* l = std::get_if<Length>(&value))
		{
			*l = detail::resolveLength(*l, ctx, percentBasis, mode);
		}
	}

	void resolveMetricValue(
		Vector2Length& value,
		const detail::UnitContext& ctx,
		detail::PercentMode mode,
		float percentBasis
	)
	{
		value.X = detail::resolveLength(value.X, ctx);
		value.Y = detail::resolveLength(value.Y, ctx);
	}

	template <class T>
	void resolveMetricValue(
		T& value,
		const detail::UnitContext& ctx,
		detail::PercentMode mode,
		float percentBasis
	)
	{
	}

	template <StyleProperty P, class T>
	void
	resolveField(T& value, const detail::UnitContext& ctx, float ownFontSize)
	{
		if constexpr (
			P == StyleProperty::FontSize || P == StyleProperty::LineHeight
		)
		{
			return;
		}

		constexpr PropertyUnitKind Kind = propertyUnitKindOf<P>();

		if constexpr (Kind == PropertyUnitKind::None)
		{
			return;
		}
		else if constexpr (Kind == PropertyUnitKind::OwnFontMetric)
		{
			resolveMetricValue(
				value,
				ctx,
				detail::PercentMode::Resolve,
				ownFontSize
			);
		}
		else
		{
			resolveMetricValue(value, ctx, detail::PercentMode::Keep, 0.0F);
		}
	}

	void resolveUnits(
		ComputedStyle& out,
		const ComputedStyle& parent,
		const detail::UnitContext& base,
		std::optional<float> fontSizeOverride
	)
	{
		detail::UnitContext ctx = base;
		ctx.ParentFontSize = parent.Inherited.FontSize.Value;
		ctx.OwnFontSize = ctx.ParentFontSize;

		if (fontSizeOverride.has_value())
		{
			out.Inherited.FontSize = Length{*fontSizeOverride};
		}
		else
		{
			out.Inherited.FontSize =
				detail::resolveFontSize(out.Inherited.FontSize, ctx);
		}
		ctx.OwnFontSize = out.Inherited.FontSize.Value;
		ctx.OwnFont =
			mtext::detail::TextShaper::ResolveFontMetrics(out, ctx.OwnFontSize);

		LineHeightType& lineHeight = out.Inherited.LineHeight;
		if (auto* length = std::get_if<Length>(&lineHeight))
		{
			detail::UnitContext lineCtx = ctx;
			lineCtx.OwnFont.LineHeight = ctx.ParentFont.LineHeight > 0.0F
											 ? ctx.ParentFont.LineHeight
											 : ctx.ParentFont.NormalLineHeight;
			*length = detail::resolveLength(
				*length,
				lineCtx,
				ctx.OwnFontSize,
				detail::PercentMode::Resolve
			);
		}

		ctx.OwnFont.LineHeight = detail::resolveUsedLineHeight(
			lineHeight,
			ctx.OwnFont,
			ctx.OwnFontSize
		);

#undef mc_styleProperty
#define mc_styleProperty(name, ...)                                            \
	resolveField<StyleProperty::name>(                                         \
		out.mc_styleGroup.name,                                                \
		ctx,                                                                   \
		ctx.OwnFontSize                                                        \
	);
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

			FontWeightType& weight = out.Inherited.FontWeight;
		float inherited = parent.Inherited.FontWeight.Value;
		if (weight.Relative)
		{
			weight = relativeFontWeight(inherited, weight.Keyword);
		}
		weight.Value = clampFontWeight(weight.Value);
	}

	template <class T> auto styleEquals(const T& a, const T& b) -> bool
	{
		return a == b;
	}

	inline auto styleEquals(float a, float b) -> bool
	{
		return a == b || (std::isnan(a) && std::isnan(b));
	}

	inline auto styleEquals(const Length& a, const Length& b) -> bool
	{
		return a.Unit == b.Unit && styleEquals(a.Value, b.Value);
	}

	template <class... Ts>
	auto styleEquals(const std::variant<Ts...>& a, const std::variant<Ts...>& b)
		-> bool
	{
		if (a.index() != b.index())
		{
			return false;
		}

		return std::visit(
			[&](const auto& value) -> bool
			{
				using T = std::decay_t<decltype(value)>;
				return styleEquals(value, std::get<T>(b));
			},
			a
		);
	}

#undef mc_styleProperty
#define mc_styleProperty(name, ...) &&styleEquals(name, b.name)
#define mc_groupEqual(fn, groupType, listMacro)                                \
	auto ComputedStyle::groupType::operator==(                                 \
		const ComputedStyle::groupType& b                                      \
	) const -> bool                                                            \
	{                                                                          \
		return true listMacro;                                                 \
	}

	mc_groupEqual(layoutSizingEqual, LayoutSizingProps, mc_layoutSizingProps) mc_groupEqual(layoutSpacingEqual, LayoutSpacingProps, mc_layoutSpacingProps) mc_groupEqual(layoutFlexEqual, LayoutFlexProps, mc_layoutFlexProps) mc_groupEqual(
		layoutPositionEqual,
		LayoutPositionProps,
		mc_layoutPosProps
	) mc_groupEqual(renderEqual, RenderProps, mc_renderPropertiesReset) mc_groupEqual(inheritedEqual, InheritedProps, mc_inheritProperties) mc_groupEqual(transformEqual, TransformProps, mc_transformProperties)

#undef mc_groupEqual
#undef mc_styleProperty

		template <StyleProperty P>
		auto blendValue(const StyleEntry& from, const StyleEntry& goal, float t)
	{
		using Value = PropTraits<P>::Value;

		auto start = getStyleEntryValue<Value>(from);
		auto end = getStyleEntryValue<Value>(goal);

		if constexpr (ClampsInterpolation<P>)
		{
			return anim::interpolate(start, end, t);
		}
		else
		{
			return anim::interpolateUnclamped(start, end, t);
		}
	}

	void ComputedStyle::Blend(
		StyleProperty prop,
		const StyleEntry& from,
		const StyleEntry& goal,
		float t
	)
	{
		switch (prop)
		{
#undef mc_animatable
#define mc_animatable(name)                                                    \
	case StyleProperty::name:                                                  \
		_ref<StyleProperty::name>() =                                          \
			blendValue<StyleProperty::name>(from, goal, t);                    \
		break;
			mc_animatableProperties
#undef mc_animatable
				default : break;
		}
	}

	void ComputedStyle::Apply(const StyleEntry& e, const ComputedStyle& parent)
	{
		mc_profileFunction();

#undef mc_styleProperty
#define mc_styleProperty(name, ...)                                            \
	case StyleProperty::name:                                                  \
		_ref<StyleProperty::name>() = e.Resolve(                               \
			parent.Get<StyleProperty::name>(),                                 \
			PropTraits<StyleProperty::name>()                                  \
		);                                                                     \
		break;

		switch (e.Prop)
		{
			mc_textProperties mc_layoutProperties mc_renderProperties
				mc_miscProperties mc_transformProperties default
				: mc_error(
					  ErrorCode::InvalidArgument,
					  "how did we get to this style? ({})",
					  (int)e.Prop
				  );
			break;
		}
	}

	auto ComputedStyle::Cascade(const StyleSet& s, const ComputedStyle& parent)
		-> ComputedStyle
	{
		return Cascade(s.Entries(), parent);
	}

	auto ComputedStyle::Cascade(
		std::span<const StyleEntry> entries,
		const ComputedStyle& parent
	) -> ComputedStyle
	{
		detail::UnitContext context;
		context.ParentFontSize = parent.Inherited.FontSize.Value;
		context.OwnFontSize = context.ParentFontSize;
		return Cascade(entries, parent, context);
	}

	auto ComputedStyle::Cascade(
		const StyleSet& s,
		const ComputedStyle& parent,
		const detail::UnitContext& context
	) -> ComputedStyle
	{
		return Cascade(s.Entries(), parent, context);
	}

	auto ComputedStyle::Cascade(
		std::span<const StyleEntry> entries,
		const ComputedStyle& parent,
		const detail::UnitContext& context
	) -> ComputedStyle
	{
		ComputedStyle out;
		out.Inherited = parent.Inherited;

		for (const auto& e : entries)
		{
			out.Apply(e, parent);
		}

		resolveUnits(out, parent, context, std::nullopt);

		return out;
	}

	auto ComputedStyle::CascadeWithFontSize(
		std::span<const StyleEntry> entries,
		const ComputedStyle& parent,
		const detail::UnitContext& context,
		float fontSize
	) -> ComputedStyle
	{
		ComputedStyle out;
		out.Inherited = parent.Inherited;

		for (const auto& e : entries)
		{
			out.Apply(e, parent);
		}

		resolveUnits(out, parent, context, fontSize);

		return out;
	}

	auto skipProperty(StyleProperty prop, std::span<const StyleProperty> skip)
		-> bool
	{
		for (auto entry : skip)
		{
			if (entry == prop)
			{
				return true;
			}
		}
		return false;
	}

	template <StyleProperty P>
	void copyRelativeField(
		ComputedStyle& dst,
		const ComputedStyle& src,
		std::span<const StyleProperty> skip
	)
	{
		if constexpr (P == StyleProperty::FontSize)
		{
			return;
		}

		if constexpr (propertyUnitKindOf<P>() == PropertyUnitKind::None)
		{
			return;
		}

		if (skipProperty(P, skip))
		{
			return;
		}
		dst.Set<P>(src.Get<P>());
	}

	void ComputedStyle::RefreshRelativeUnits(
		const ComputedStyle& resolved,
		std::span<const StyleProperty> skip
	)
	{
#undef mc_styleProperty
#define mc_styleProperty(name, ...)                                            \
	copyRelativeField<StyleProperty::name>(*this, resolved, skip);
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
	}

	auto ComputedStyle::operator==(const ComputedStyle& b) const -> bool
	{
		return ChangedGroups(*this, b) == 0;
	}

	auto ComputedStyle::ChangedGroups(
		const ComputedStyle& a,
		const ComputedStyle& b
	) -> std::uint8_t
	{
		std::uint8_t groups = 0;
		if (a.LayoutSizing != b.LayoutSizing)
		{
			groups |= GroupBit(StylePropertyGroup::LayoutSizing);
		}
		if (a.LayoutSpacing != b.LayoutSpacing)
		{
			groups |= GroupBit(StylePropertyGroup::LayoutSpacing);
		}
		if (a.LayoutFlex != b.LayoutFlex)
		{
			groups |= GroupBit(StylePropertyGroup::LayoutFlex);
		}
		if (a.LayoutPosition != b.LayoutPosition)
		{
			groups |= GroupBit(StylePropertyGroup::LayoutPosition);
		}
		if (a.Render != b.Render)
		{
			groups |= GroupBit(StylePropertyGroup::Render);
		}
		if (a.Inherited != b.Inherited)
		{
			groups |= GroupBit(StylePropertyGroup::Inherited);
		}
		if (a.Transform != b.Transform)
		{
			groups |= GroupBit(StylePropertyGroup::Transform);
		}
		return groups;
	}
}
