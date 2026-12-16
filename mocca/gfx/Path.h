#pragma once
#include "utils/Math.h"
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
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

	enum class PathFit : uint8_t
	{
		Contain,
		Cover,
		Fill,
	};

	struct PathPoint
	{
	public:
		PathVerb Verb = PathVerb::Move;
		Vector2 P[3]{};

		constexpr auto operator==(const PathPoint&) const -> bool = default;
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
		void Truncate(std::size_t count);

		[[nodiscard]] auto operator==(const Path& other) const -> bool;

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

		struct ParseError
		{
		public:
			bool Ok = true;
			std::size_t Offset = 0;
			std::string_view Message;
		};

		static auto ParsePathData(std::string_view data, Path& out)
			-> ParseError;

	private:
		std::vector<PathPoint> _points;
	};
}
