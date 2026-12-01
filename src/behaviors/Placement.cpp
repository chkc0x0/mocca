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

	auto computePopupPlacement(
		const Rectangle& anchor,
		const Rectangle& content,
		const Rectangle& bounds,
		const PopupPlacementOptions& options
	) -> PopupPlacementResult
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

		auto place = [&](PopupSide side) -> Rectangle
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
		};

		EdgeSizes pad{
			.Top = options.Padding,
			.Right = options.Padding,
			.Bottom = options.Padding,
			.Left = options.Padding,
		};
		Rectangle inner = bounds.Inset(pad);

		auto mainSpace = [&](PopupSide side) -> float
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
		};

		auto mainExtent = [&](PopupSide side) -> float
		{ return isVerticalSide(side) ? size.Height : size.Width; };

		auto mainOverflowFor = [&](PopupSide side) -> float
		{ return std::max(0.0F, mainExtent(side) - mainSpace(side)); };

		PopupSide side = options.Preferred.Side;
		bool flipped = false;

		if (options.Flip)
		{
			float preferredOverflow = mainOverflowFor(side);
			if (preferredOverflow > 0.0F)
			{
				PopupSide alt = oppositeSide(side);
				float altOverflow = mainOverflowFor(alt);
				if (altOverflow < preferredOverflow)
				{
					side = alt;
					flipped = true;
				}
			}
		}

		Rectangle frame = place(side);

		bool shifted = false;
		if (options.Shift)
		{
			bool vertical = isVerticalSide(side);
			if (vertical)
			{
				float lo = inner.X;
				float hi = inner.X + inner.Width - frame.Width;
				if (frame.Width <= inner.Width)
				{
					float next = mocca::clamp(frame.X, lo, hi);
					if (next != frame.X)
					{
						frame.X = next;
						shifted = true;
					}
				}
			}
			else
			{
				float lo = inner.Y;
				float hi = inner.Y + inner.Height - frame.Height;
				if (frame.Height <= inner.Height)
				{
					float next = mocca::clamp(frame.Y, lo, hi);
					if (next != frame.Y)
					{
						frame.Y = next;
						shifted = true;
					}
				}
			}
		}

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
