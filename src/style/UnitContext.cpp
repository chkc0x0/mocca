#include "style/UnitContext.h"
#include <algorithm>

namespace mocca::styles::detail
{
	auto resolveWithBasis(
		const Length& length,
		float emFontSize,
		const FontMetrics& font,
		const UnitContext& ctx,
		float percentBasis,
		PercentMode percentMode
	) -> Length
	{
		if (isAbsoluteUnit(length.Unit))
		{
			return {
				LengthUnit::Pixels,
				length.Value * absoluteUnitScale(length.Unit),
			};
		}

		auto percent = [&](float basis) -> Length
		{
			if (percentMode == PercentMode::Resolve)
			{
				return {
					LengthUnit::Pixels,
					length.Value / 100.0F * basis,
				};
			}
			return length;
		};

		auto viewport = [&](float width, float height) -> Length
		{
			switch (length.Unit)
			{
			case LengthUnit::Vw:
			case LengthUnit::Vi:
			case LengthUnit::Svw:
			case LengthUnit::Svi:
			case LengthUnit::Lvw:
			case LengthUnit::Lvi:
			case LengthUnit::Dvw:
			case LengthUnit::Dvi:
			case LengthUnit::Cqw:
			case LengthUnit::Cqi:
				return {LengthUnit::Pixels, length.Value / 100.0F * width};
			case LengthUnit::Vh:
			case LengthUnit::Vb:
			case LengthUnit::Svh:
			case LengthUnit::Svb:
			case LengthUnit::Lvh:
			case LengthUnit::Lvb:
			case LengthUnit::Dvh:
			case LengthUnit::Dvb:
			case LengthUnit::Cqh:
			case LengthUnit::Cqb:
				return {
					LengthUnit::Pixels,
					length.Value / 100.0F * height,
				};
			case LengthUnit::Vmin:
			case LengthUnit::Svmin:
			case LengthUnit::Lvmin:
			case LengthUnit::Dvmin:
			case LengthUnit::Cqmin:
				return {
					LengthUnit::Pixels,
					length.Value / 100.0F * std::min(width, height),
				};
			case LengthUnit::Vmax:
			case LengthUnit::Svmax:
			case LengthUnit::Lvmax:
			case LengthUnit::Dvmax:
			case LengthUnit::Cqmax:
				return {
					LengthUnit::Pixels,
					length.Value / 100.0F * std::max(width, height),
				};
			default:
				break;
			}

			return {LengthUnit::Pixels, length.Value};
		};

		switch (length.Unit)
		{
		case LengthUnit::Percent:
			return percent(percentBasis);
		case LengthUnit::Em:
			return {LengthUnit::Pixels, length.Value * emFontSize};
		case LengthUnit::Rem:
			return {LengthUnit::Pixels, length.Value * ctx.RootFontSize};
		case LengthUnit::Ex:
			return {
				LengthUnit::Pixels,
				length.Value * resolveMetric(font.XHeight, 0.5F, emFontSize),
			};
		case LengthUnit::Cap:
			return {
				LengthUnit::Pixels,
				length.Value * resolveMetric(font.CapHeight, 0.7F, emFontSize),
			};
		case LengthUnit::Ch:
			return {
				LengthUnit::Pixels,
				length.Value *
					resolveMetric(font.ZeroAdvance, 0.5F, emFontSize),
			};
		case LengthUnit::Ic:
			return {
				LengthUnit::Pixels,
				length.Value *
					resolveMetric(font.IdeographicAdvance, 1.0F, emFontSize),
			};
		case LengthUnit::Lh:
			return {
				LengthUnit::Pixels,
				length.Value * resolveLineHeight(font, emFontSize),
			};
		case LengthUnit::Rex:
			return {
				LengthUnit::Pixels,
				length.Value *
					resolveMetric(ctx.RootFont.XHeight, 0.5F, ctx.RootFontSize),
			};
		case LengthUnit::Rcap:
			return {
				LengthUnit::Pixels,
				length.Value * resolveMetric(
								   ctx.RootFont.CapHeight,
								   0.7F,
								   ctx.RootFontSize
							   ),
			};
		case LengthUnit::Rch:
			return {
				LengthUnit::Pixels,
				length.Value * resolveMetric(
								   ctx.RootFont.ZeroAdvance,
								   0.5F,
								   ctx.RootFontSize
							   ),
			};
		case LengthUnit::Ric:
			return {
				LengthUnit::Pixels,
				length.Value * resolveMetric(
								   ctx.RootFont.IdeographicAdvance,
								   1.0F,
								   ctx.RootFontSize
							   ),
			};
		case LengthUnit::Rlh:
			return {
				LengthUnit::Pixels,
				length.Value *
					resolveLineHeight(ctx.RootFont, ctx.RootFontSize),
			};
		case LengthUnit::Svw:
		case LengthUnit::Svh:
		case LengthUnit::Svmin:
		case LengthUnit::Svmax:
		case LengthUnit::Svi:
		case LengthUnit::Svb:
			return viewport(smallWidth(ctx), smallHeight(ctx));
		case LengthUnit::Cqw:
		case LengthUnit::Cqh:
		case LengthUnit::Cqi:
		case LengthUnit::Cqb:
		case LengthUnit::Cqmin:
		case LengthUnit::Cqmax:
			return viewport(containerWidth(ctx), containerHeight(ctx));
		case LengthUnit::Vw:
		case LengthUnit::Vh:
		case LengthUnit::Vmin:
		case LengthUnit::Vmax:
		case LengthUnit::Vi:
		case LengthUnit::Vb:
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
			return viewport(ctx.ViewportWidth, ctx.ViewportHeight);
		default:
			break;
		}

		return {LengthUnit::Pixels, length.Value};
	}
}
