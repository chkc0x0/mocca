#pragma once
#include "utils/Math.h"
#include <cstdint>
#include <span>
#include <vector>

namespace mocca::gfx
{
	enum class FillType : uint8_t
	{
		Winding,
		EvenOdd,
	};

	enum class PathVerb : uint8_t
	{
		Move,
		Line,
		Quad,
		Cubic,
		Close,
	};

	struct PathPoint
	{
	public:
		PathVerb Verb = PathVerb::Move;
		Vector2 P[3]{};
	};

	class Path
	{
	public:
		auto MoveTo(float x, float y) -> Path&;
		auto LineTo(float x, float y) -> Path&;
		auto QuadTo(float cx, float cy, float x, float y) -> Path&;
		auto
		CubicTo(float c1x, float c1y, float c2x, float c2y, float x, float y)
			-> Path&;

		auto ArcTo(
			float rx,
			float ry,
			float xRotation,
			bool largeArc,
			bool sweep,
			float x,
			float y
		) -> Path&;

		auto Close() -> Path&;

		auto AddRect(const Rectangle& rect) -> Path&;
		auto AddRRect(const RRect& rrect) -> Path&;
		auto AddOval(const Rectangle& rect) -> Path&;

		void Reset();

		[[nodiscard]] auto Segments() const -> std::span<const PathPoint>
		{
			return _points;
		}

		[[nodiscard]] auto Bounds() const -> Rectangle;
		[[nodiscard]] auto IsEmpty() const -> bool
		{
			return _points.empty();
		}

		[[nodiscard]] auto CurrentPoint() const -> Vector2;

		FillType Fill = FillType::Winding;

	private:
		std::vector<PathPoint> _points;
	};
}
