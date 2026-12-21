#include "utils/Math.h"
#include <utility>
#include <algorithm>
#include <cmath>

namespace mocca
{
	inline auto clampRadius(float radius, const Rectangle& rect) -> float
	{
		float limit = std::min(rect.Width, rect.Height) * 0.5F;
		return std::max(0.0F, std::min(radius, limit));
	}

	auto RRect::Inset(const EdgeSizes& border) const -> RRect
	{
		RRect inner{};
		inner.Rect.X = Rect.X + border.Left;
		inner.Rect.Y = Rect.Y + border.Top;
		inner.Rect.Width = Rect.Width - border.Left - border.Right;
		inner.Rect.Height = Rect.Height - border.Top - border.Bottom;

		inner.Radii.TopLeft = clampRadius(
			Radii.TopLeft - std::max(border.Top, border.Left),
			inner.Rect
		);
		inner.Radii.TopRight = clampRadius(
			Radii.TopRight - std::max(border.Top, border.Right),
			inner.Rect
		);
		inner.Radii.BottomRight = clampRadius(
			Radii.BottomRight - std::max(border.Bottom, border.Right),
			inner.Rect
		);
		inner.Radii.BottomLeft = clampRadius(
			Radii.BottomLeft - std::max(border.Bottom, border.Left),
			inner.Rect
		);

		return inner;
	}

	auto clamp(float value, float min, float max) -> float
	{
		if (min > max)
		{
			std::swap(min, max);
		}
		return std::clamp(value, min, max);
	}

	auto clamp(int value, int min, int max) -> int
	{
		if (min > max)
		{
			std::swap(min, max);
		}
		return std::clamp(value, min, max);
	}

	auto Rectangle::FromPoints(Vector2 a, Vector2 b) -> Rectangle
	{
		return {
			.X = std::min(a.X, b.X),
			.Y = std::min(a.Y, b.Y),
			.Width = std::abs(b.X - a.X),
			.Height = std::abs(b.Y - a.Y),
		};
	}

	auto Rectangle::Inset(const EdgeSizes& by) const -> Rectangle
	{
		return {
			.X = X + by.Left,
			.Y = Y + by.Top,
			.Width = Width - by.Left - by.Right,
			.Height = Height - by.Top - by.Bottom,
		};
	}

	auto Rectangle::Center() const -> Vector2
	{
		return {
			.X = X + (Width * 0.5F),
			.Y = Y + (Height * 0.5F),
		};
	}

	auto Rectangle::Outset(const EdgeSizes& by) const -> Rectangle
	{
		return {
			.X = X - by.Left,
			.Y = Y - by.Top,
			.Width = Width + by.Left + by.Right,
			.Height = Height + by.Top + by.Bottom,
		};
	}
	auto Rectangle::Clamp(const Rectangle& rect, const Rectangle& bounds)
		-> Rectangle
	{
		Rectangle out = rect;

		if (rect.Width >= bounds.Width)
		{
			out.X = bounds.X;
		}
		else
		{
			out.X =
				clamp(rect.X, bounds.X, bounds.X + bounds.Width - rect.Width);
		}

		if (rect.Height >= bounds.Height)
		{
			out.Y = bounds.Y;
		}
		else
		{
			out.Y =
				clamp(rect.Y, bounds.Y, bounds.Y + bounds.Height - rect.Height);
		}

		return out;
	}

	[[nodiscard]] auto Rectangle::Intersect(const Rectangle& other) const
		-> Rectangle
	{
		float x1 = std::max(X, other.X);
		float y1 = std::max(Y, other.Y);
		float x2 = std::min(X + Width, other.X + other.Width);
		float y2 = std::min(Y + Height, other.Y + other.Height);

		if (x2 < x1 || y2 < y1)
		{
			return {.X = x1, .Y = y1, .Width = 0, .Height = 0};
		}

		return {.X = x1, .Y = y1, .Width = x2 - x1, .Height = y2 - y1};
	}

	[[nodiscard]] auto Rectangle::Intersects(const Rectangle& other) const
		-> bool
	{
		return X < other.X + other.Width && other.X < X + Width &&
			   Y < other.Y + other.Height && other.Y < Y + Height;
	}

	[[nodiscard]] auto Rectangle::Union(const Rectangle& other) const
		-> Rectangle
	{
		if (IsEmpty())
		{
			return other;
		}
		if (other.IsEmpty())
		{
			return *this;
		}

		float x1 = std::min(X, other.X);
		float y1 = std::min(Y, other.Y);
		float x2 = std::max(X + Width, other.X + other.Width);
		float y2 = std::max(Y + Height, other.Y + other.Height);

		return {.X = x1, .Y = y1, .Width = x2 - x1, .Height = y2 - y1};
	}

	[[nodiscard]] auto Rectangle::Contains(Vector2 p) const -> bool
	{
		return p.X >= X && p.X < X + Width && p.Y >= Y && p.Y < Y + Height;
	}

	[[nodiscard]] auto Rectangle::IsEmpty() const -> bool
	{
		return Width <= 0 || Height <= 0;
	}

	auto Vector2::Length() const -> float
	{
		return std::sqrt((X * X) + (Y * Y));
	}

	auto Vector2::Distance(Vector2 b) const -> float
	{
		float dx = b.X - X;
		float dy = b.Y - Y;
		return std::sqrt((dx * dx) + (dy * dy));
	}
}
