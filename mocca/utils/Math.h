#pragma once

namespace mocca
{
	struct Vector2
	{
		float X;
		float Y;

		[[nodiscard]] auto Length() const -> float;
		constexpr auto operator==(const Vector2&) const -> bool = default;

		[[nodiscard]] auto Distance(Vector2 b) const -> float;
	};

	struct IVec2
	{
		int X;
		int Y;
	};

	struct EdgeSizes
	{
	public:
		float Top;
		float Right;
		float Bottom;
		float Left;
	};

	struct Rectangle
	{
		float X;
		float Y;
		float Width;
		float Height;

		constexpr auto operator==(const Rectangle&) const -> bool = default;

		static auto FromPoints(Vector2 a, Vector2 b) -> Rectangle;
		[[nodiscard]] auto Inset(const EdgeSizes& by) const -> Rectangle;
		[[nodiscard]] auto Center() const -> Vector2;
		[[nodiscard]] auto Outset(const EdgeSizes& by) const -> Rectangle;

		static auto Clamp(const Rectangle& rect, const Rectangle& bounds)
			-> Rectangle;

		[[nodiscard]] auto Intersect(const Rectangle& other) const -> Rectangle;

		[[nodiscard]] auto Intersects(const Rectangle& other) const -> bool;

		[[nodiscard]] auto Union(const Rectangle& other) const -> Rectangle;

		[[nodiscard]] auto Contains(Vector2 p) const -> bool;

		[[nodiscard]] auto IsEmpty() const -> bool;
	};

	struct CornerRadii
	{
	public:
		float TopLeft;
		float TopRight;
		float BottomRight;
		float BottomLeft;

		[[nodiscard]] auto HasRadius() const -> bool
		{
			return TopLeft > 0 || TopRight > 0 || BottomRight > 0 ||
				   BottomLeft > 0;
		}
	};

	struct RRect
	{
	public:
		Rectangle Rect;
		CornerRadii Radii;

		[[nodiscard]] auto Inset(const EdgeSizes& border) const -> RRect;
		[[nodiscard]] auto IsEmpty() const -> bool
		{
			return Rect.IsEmpty();
		}
	};

	[[nodiscard]] auto clamp(float value, float min, float max) -> float;
	[[nodiscard]] auto clamp(int value, int min, int max) -> int;
}
