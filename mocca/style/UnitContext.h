#pragma once
#include "Length.h"
#include "StyleValue.h"

namespace mocca::styles::detail
{
	struct FontMetrics
	{
		float XHeight = 0.0F;
		float CapHeight = 0.0F;
		float ZeroAdvance = 0.0F;
		float IdeographicAdvance = 0.0F;
		float NormalLineHeight = 0.0F;
		float LineHeight = 0.0F;

		auto operator==(const FontMetrics&) const -> bool = default;
	};

	struct UnitContext
	{
		float ParentFontSize = ::mocca::styles::RootFontSize;
		float OwnFontSize = ::mocca::styles::RootFontSize;
		float RootFontSize = ::mocca::styles::RootFontSize;
		float ViewportWidth = 0.0F;
		float ViewportHeight = 0.0F;
		float SmallViewportWidth = 0.0F;
		float SmallViewportHeight = 0.0F;
		float ContainerWidth = 0.0F;
		float ContainerHeight = 0.0F;
		FontMetrics ParentFont;
		FontMetrics OwnFont;
		FontMetrics RootFont;
	};

	enum class PercentMode : char
	{
		Keep,
		Resolve,
	};

	inline auto resolveMetric(float metric, float fallbackRatio, float fontSize)
		-> float
	{
		return metric > 0.0F ? metric : fallbackRatio * fontSize;
	}

	inline auto resolveLineHeight(const FontMetrics& font, float fontSize)
		-> float
	{
		if (font.LineHeight > 0.0F)
		{
			return font.LineHeight;
		}
		if (font.NormalLineHeight > 0.0F)
		{
			return font.NormalLineHeight;
		}
		return fontSize * 1.2F;
	}

	inline auto resolveUsedLineHeight(
		const LineHeightType& value,
		const FontMetrics& font,
		float fontSize
	) -> float
	{
		if (const auto* number = std::get_if<float>(&value))
		{
			return *number * fontSize;
		}
		if (const auto* length = std::get_if<Length>(&value))
		{
			return length->Value;
		}
		if (font.NormalLineHeight > 0.0F)
		{
			return font.NormalLineHeight;
		}
		return fontSize * 1.2F;
	}

	inline auto smallWidth(const UnitContext& ctx) -> float
	{
		return ctx.SmallViewportWidth > 0.0F ? ctx.SmallViewportWidth
											 : ctx.ViewportWidth;
	}

	inline auto smallHeight(const UnitContext& ctx) -> float
	{
		return ctx.SmallViewportHeight > 0.0F ? ctx.SmallViewportHeight
											  : ctx.ViewportHeight;
	}

	inline auto containerWidth(const UnitContext& ctx) -> float
	{
		return ctx.ContainerWidth > 0.0F ? ctx.ContainerWidth : smallWidth(ctx);
	}

	inline auto containerHeight(const UnitContext& ctx) -> float
	{
		return ctx.ContainerHeight > 0.0F ? ctx.ContainerHeight
										  : smallHeight(ctx);
	}

	auto resolveWithBasis(
		const Length& length,
		float emFontSize,
		const FontMetrics& font,
		const UnitContext& ctx,
		float percentBasis,
		PercentMode percentMode
	) -> Length;

	inline auto resolveLength(
		const Length& length,
		const UnitContext& ctx,
		float percentBasis = 0.0F,
		PercentMode percentMode = PercentMode::Keep
	) -> Length
	{
		return resolveWithBasis(
			length,
			ctx.OwnFontSize,
			ctx.OwnFont,
			ctx,
			percentBasis,
			percentMode
		);
	}

	inline auto resolveFontSize(const Length& length, const UnitContext& ctx)
		-> Length
	{
		return resolveWithBasis(
			length,
			ctx.ParentFontSize,
			ctx.ParentFont,
			ctx,
			ctx.ParentFontSize,
			PercentMode::Resolve
		);
	}
}
