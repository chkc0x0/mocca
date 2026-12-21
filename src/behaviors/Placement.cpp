#include "behaviors/Placement.h"
#include <algorithm>

namespace mocca::behaviors
{
	auto crossBase(PopupAlign align, float start, float extent, float size)
		-> float
	{
		switch (align)
		{
		case PopupAlign::Start:
			return start;
		case PopupAlign::Center:
			return start + ((extent - size) * 0.5F);
		case PopupAlign::End:
			return start + extent - size;
		}

		return start;
	}

	auto mainOverflow(float lo, float hi, float boundLo, float boundHi) -> float
	{
		if (lo < boundLo)
		{
			return boundLo - lo;
		}
		if (hi > boundHi)
		{
			return hi - boundHi;
		}
		return 0.0F;
	}

	auto popupSize(
		const Rectangle& content,
		const PopupPlacementOptions& options
	) -> Rectangle
	{
		Rectangle size = content;

		if (options.MaxWidth > 0.0F)
		{
			size.Width = std::min(size.Width, options.MaxWidth);
		}

		if (options.MaxHeight > 0.0F)
		{
			size.Height = std::min(size.Height, options.MaxHeight);
		}

		return size;
	}

	auto placeOnSide(
		PopupSide side,
		const Rectangle& anchor,
		const Rectangle& size,
		const PopupPlacementOptions& options
	) -> Rectangle
	{
		bool vertical = isVerticalSide(side);

		Rectangle frame{
			.X = 0.0F,
			.Y = 0.0F,
			.Width = size.Width,
			.Height = size.Height,
		};

		switch (side)
		{
		case PopupSide::Bottom:
			frame.Y = anchor.Y + anchor.Height + options.Offset.Main;
			break;
		case PopupSide::Top:
			frame.Y = anchor.Y - size.Height - options.Offset.Main;
			break;
		case PopupSide::Right:
			frame.X = anchor.X + anchor.Width + options.Offset.Main;
			break;
		case PopupSide::Left:
			frame.X = anchor.X - size.Width - options.Offset.Main;
			break;
		}

		float crossStart = vertical ? anchor.X : anchor.Y;
		float crossExtent = vertical ? anchor.Width : anchor.Height;
		float crossSize = vertical ? size.Width : size.Height;
		float crossPos = crossBase(
								   options.Preferred.Align,
								   crossStart,
								   crossExtent,
								   crossSize
							   ) +
							   options.Offset.Cross;

		if (vertical)
		{
			frame.X = crossPos;
		}
		else
		{
			frame.Y = crossPos;
		}

		return frame;
	}

	// Free space along the side's axis, inside the padded bounds.
	auto sideSpace(
		PopupSide side,
		const Rectangle& anchor,
		const Rectangle& inner,
		const PopupPlacementOptions& options
	) -> float
	{
		switch (side)
		{
		case PopupSide::Bottom:
			return (inner.Y + inner.Height) -
				   (anchor.Y + anchor.Height + options.Offset.Main);
		case PopupSide::Top:
			return (anchor.Y - options.Offset.Main) - inner.Y;
		case PopupSide::Right:
			return (inner.X + inner.Width) -
				   (anchor.X + anchor.Width + options.Offset.Main);
		case PopupSide::Left:
			return (anchor.X - options.Offset.Main) - inner.X;
		}

		return 0.0F;
	}

	auto sideOverflow(
		PopupSide side,
		const Rectangle& anchor,
		const Rectangle& inner,
		const Rectangle& size,
		const PopupPlacementOptions& options
	) -> float
	{
		float extent = isVerticalSide(side) ? size.Height : size.Width;
		return std::max(0.0F, extent - sideSpace(side, anchor, inner, options));
	}

	auto sideAfterFlip(
		PopupSide side,
		const Rectangle& anchor,
		const Rectangle& inner,
		const Rectangle& size,
		const PopupPlacementOptions& options
	) -> PopupSide
	{
		float overflow = sideOverflow(side, anchor, inner, size, options);

		if (overflow <= 0.0F)
		{
			return side;
		}

		PopupSide alt = oppositeSide(side);
		return sideOverflow(alt, anchor, inner, size, options) < overflow
				   ? alt
				   : side;
	}

	auto shiftIntoInner(Rectangle& frame, const Rectangle& inner, bool vertical)
		-> bool
	{
		if (vertical)
		{
			if (frame.Width > inner.Width)
			{
				return false;
			}

			float next = mocca::clamp(
				frame.X,
				inner.X,
				inner.X + inner.Width - frame.Width
			);

			if (next == frame.X)
			{
				return false;
			}

			frame.X = next;
			return true;
		}

		if (frame.Height > inner.Height)
		{
			return false;
		}

		float next = mocca::clamp(
			frame.Y,
			inner.Y,
			inner.Y + inner.Height - frame.Height
		);

		if (next == frame.Y)
		{
			return false;
		}

		frame.Y = next;
		return true;
	}

	auto computePopupPlacement(
		const Rectangle& anchor,
		const Rectangle& content,
		const Rectangle& bounds,
		const PopupPlacementOptions& options
	) -> PopupPlacementResult
	{
		Rectangle size = popupSize(content, options);

		EdgeSizes pad{
			.Top = options.Padding,
			.Right = options.Padding,
			.Bottom = options.Padding,
			.Left = options.Padding,
		};
		Rectangle inner = bounds.Inset(pad);

		PopupSide side = options.Preferred.Side;
		bool flipped = false;

		if (options.Flip)
		{
			PopupSide chosen =
				sideAfterFlip(side, anchor, inner, size, options);
			flipped = chosen != side;
			side = chosen;
		}

		Rectangle frame = placeOnSide(side, anchor, size, options);

		bool shifted = options.Shift &&
							 shiftIntoInner(frame, inner, isVerticalSide(side));

		float overflowX = mainOverflow(
			frame.X,
			frame.X + frame.Width,
			inner.X,
			inner.X + inner.Width
		);
		float overflowY = mainOverflow(
			frame.Y,
			frame.Y + frame.Height,
			inner.Y,
			inner.Y + inner.Height
		);
		bool clamped = overflowX > 0.0F || overflowY > 0.0F;

		frame = Rectangle::Clamp(frame, inner);

		return PopupPlacementResult{
			.Frame = frame,
			.Side = side,
			.PreferredSide = options.Preferred.Side,
			.Flipped = flipped,
			.Shifted = shifted,
			.Clamped = clamped,
			.OverflowX = overflowX,
			.OverflowY = overflowY,
		};
	}
}
