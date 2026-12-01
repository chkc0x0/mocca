#pragma once
#include "utils/Math.h"
#include <cstdint>

namespace mocca::behaviors
{
	enum class PopupSide : uint8_t
	{
		Top,
		Right,
		Bottom,
		Left,
	};

	enum class PopupAlign : uint8_t
	{
		Start,
		Center,
		End,
	};

	struct PopupPlacement
	{
		PopupSide Side = PopupSide::Bottom;
		PopupAlign Align = PopupAlign::Center;
	};

	struct PopupOffset
	{
		float Main = 0.0F;
		float Cross = 0.0F;
	};

	struct PopupPlacementOptions
	{
		PopupPlacement Preferred{};
		PopupOffset Offset{};
		float Padding = 0.0F;
		bool Flip = true;
		bool Shift = true;
		float MaxWidth = 0.0F;
		float MaxHeight = 0.0F;
	};

	struct PopupPlacementResult
	{
		Rectangle Frame{};
		PopupSide Side = PopupSide::Bottom;
		PopupSide PreferredSide = PopupSide::Bottom;
		bool Flipped = false;
		bool Shifted = false;
		bool Clamped = false;
		float OverflowX = 0.0F;
		float OverflowY = 0.0F;
	};

	[[nodiscard]] constexpr auto oppositeSide(PopupSide side) -> PopupSide
	{
		switch (side)
		{
		case PopupSide::Top:
			return PopupSide::Bottom;
		case PopupSide::Right:
			return PopupSide::Left;
		case PopupSide::Bottom:
			return PopupSide::Top;
		case PopupSide::Left:
			return PopupSide::Right;
		}

		return PopupSide::Bottom;
	}

	[[nodiscard]] constexpr auto isVerticalSide(PopupSide side) -> bool
	{
		return side == PopupSide::Top || side == PopupSide::Bottom;
	}

	[[nodiscard]] auto computePopupPlacement(
		const Rectangle& anchor,
		const Rectangle& content,
		const Rectangle& bounds,
		const PopupPlacementOptions& options = {}
	) -> PopupPlacementResult;
}
