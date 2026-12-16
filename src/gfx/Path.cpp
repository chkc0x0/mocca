#include "gfx/Path.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

namespace mocca::gfx
{
	constexpr float Kappa = 0.5522847498F;

	auto endPoint(const PathPoint& point) -> Vector2
	{
		switch (point.Verb)
		{
		case PathVerb::Quad:
			return point.P[1];
		case PathVerb::Cubic:
			return point.P[2];
		default:
			return point.P[0];
		}
	}

	auto angleBetween(float ux, float uy, float vx, float vy) -> float
	{
		return std::atan2((ux * vy) - (uy * vx), (ux * vx) + (uy * vy));
	}

	auto ellipsePoint(
		float cx,
		float cy,
		float rx,
		float ry,
		float cosPhi,
		float sinPhi,
		float theta
	) -> Vector2
	{
		float px = rx * std::cos(theta);
		float py = ry * std::sin(theta);
		return {
			.X = (cosPhi * px) - (sinPhi * py) + cx,
			.Y = (sinPhi * px) + (cosPhi * py) + cy,
		};
	}

	auto
	ellipseTangent(float rx, float ry, float cosPhi, float sinPhi, float theta)
		-> Vector2
	{
		float dx = -rx * std::sin(theta);
		float dy = ry * std::cos(theta);
		return {
			.X = (cosPhi * dx) - (sinPhi * dy),
			.Y = (sinPhi * dx) + (cosPhi * dy),
		};
	}

	auto effectiveRadii(const Rectangle& rect, CornerRadii radii) -> CornerRadii
	{
		float scale = 1.0F;
		auto fit = [&scale](float sum, float length) -> void
		{
			if (sum > length && sum > 0.0F)
			{
				scale = std::min(scale, length / sum);
			}
		};

		fit(radii.TopLeft + radii.TopRight, rect.Width);
		fit(radii.BottomLeft + radii.BottomRight, rect.Width);
		fit(radii.TopLeft + radii.BottomLeft, rect.Height);
		fit(radii.TopRight + radii.BottomRight, rect.Height);

		if (scale < 1.0F)
		{
			radii.TopLeft *= scale;
			radii.TopRight *= scale;
			radii.BottomRight *= scale;
			radii.BottomLeft *= scale;
		}

		return radii;
	}

	auto Path::MoveTo(float x, float y) -> Path&
	{
		PathPoint point{.Verb = PathVerb::Move};
		point.P[0] = {.X = x, .Y = y};
		_points.push_back(point);
		return *this;
	}

	auto Path::LineTo(float x, float y) -> Path&
	{
		PathPoint point{.Verb = PathVerb::Line};
		point.P[0] = {.X = x, .Y = y};
		_points.push_back(point);
		return *this;
	}

	auto Path::QuadTo(float cx, float cy, float x, float y) -> Path&
	{
		PathPoint point{.Verb = PathVerb::Quad};
		point.P[0] = {.X = cx, .Y = cy};
		point.P[1] = {.X = x, .Y = y};
		_points.push_back(point);
		return *this;
	}

	auto
	Path::CubicTo(float c1x, float c1y, float c2x, float c2y, float x, float y)
		-> Path&
	{
		PathPoint point{.Verb = PathVerb::Cubic};
		point.P[0] = {.X = c1x, .Y = c1y};
		point.P[1] = {.X = c2x, .Y = c2y};
		point.P[2] = {.X = x, .Y = y};
		_points.push_back(point);
		return *this;
	}

	auto Path::ArcTo(
		float rx,
		float ry,
		float xRotation,
		bool largeArc,
		bool sweep,
		float x,
		float y
	) -> Path&
	{
		Vector2 start = CurrentPoint();
		Vector2 end{.X = x, .Y = y};

		if (std::abs(rx) <= 0.0F || std::abs(ry) <= 0.0F)
		{
			return LineTo(x, y);
		}

		if (start == end)
		{
			return *this;
		}

		rx = std::abs(rx);
		ry = std::abs(ry);

		float phi = xRotation * std::numbers::pi_v<float> / 180.0F;
		float cosPhi = std::cos(phi);
		float sinPhi = std::sin(phi);

		float dx = (start.X - end.X) * 0.5F;
		float dy = (start.Y - end.Y) * 0.5F;
		float x1p = (cosPhi * dx) + (sinPhi * dy);
		float y1p = (-sinPhi * dx) + (cosPhi * dy);

		float lambda = ((x1p * x1p) / (rx * rx)) + ((y1p * y1p) / (ry * ry));
		if (lambda > 1.0F)
		{
			float grow = std::sqrt(lambda);
			rx *= grow;
			ry *= grow;
		}

		float rxSq = rx * rx;
		float rySq = ry * ry;
		float numerator = (rxSq * rySq) - (rxSq * y1p * y1p) -
						  (rySq * x1p * x1p);
		float denominator = (rxSq * y1p * y1p) + (rySq * x1p * x1p);
		float factor = denominator > 0.0F
						   ? std::sqrt(std::max(0.0F, numerator / denominator))
						   : 0.0F;
		if (largeArc == sweep)
		{
			factor = -factor;
		}

		float cxp = factor * rx * y1p / ry;
		float cyp = -factor * ry * x1p / rx;

		float cx = (cosPhi * cxp) - (sinPhi * cyp) + ((start.X + end.X) * 0.5F);
		float cy = (sinPhi * cxp) + (cosPhi * cyp) + ((start.Y + end.Y) * 0.5F);

		float theta1 =
			angleBetween(1.0F, 0.0F, (x1p - cxp) / rx, (y1p - cyp) / ry);
		float deltaTheta = angleBetween(
			(x1p - cxp) / rx,
			(y1p - cyp) / ry,
			(-x1p - cxp) / rx,
			(-y1p - cyp) / ry
		);

		if (!sweep && deltaTheta > 0.0F)
		{
			deltaTheta -= 2.0F * std::numbers::pi_v<float>;
		}
		else if (sweep && deltaTheta < 0.0F)
		{
			deltaTheta += 2.0F * std::numbers::pi_v<float>;
		}

		constexpr float MaxSegment = std::numbers::pi_v<float> * 0.5F;
		auto segments = static_cast<int>(
			std::ceil(std::abs(deltaTheta) / MaxSegment)
		);
		segments = std::max(segments, 1);

		float step = deltaTheta / static_cast<float>(segments);
		float alpha = (4.0F / 3.0F) * std::tan(step * 0.25F);

		for (int i = 0; i < segments; i++)
		{
			float from = theta1 + (step * static_cast<float>(i));
			float to = from + step;

			Vector2 p0 = ellipsePoint(cx, cy, rx, ry, cosPhi, sinPhi, from);
			Vector2 p1 = ellipsePoint(cx, cy, rx, ry, cosPhi, sinPhi, to);
			Vector2 t0 = ellipseTangent(rx, ry, cosPhi, sinPhi, from);
			Vector2 t1 = ellipseTangent(rx, ry, cosPhi, sinPhi, to);

			CubicTo(
				p0.X + (alpha * t0.X),
				p0.Y + (alpha * t0.Y),
				p1.X - (alpha * t1.X),
				p1.Y - (alpha * t1.Y),
				p1.X,
				p1.Y
			);
		}

		return *this;
	}

	auto Path::Close() -> Path&
	{
		_points.push_back(PathPoint{.Verb = PathVerb::Close});
		return *this;
	}

	auto Path::AddRect(const Rectangle& rect) -> Path&
	{
		if (rect.IsEmpty())
		{
			return *this;
		}

		float right = rect.X + rect.Width;
		float bottom = rect.Y + rect.Height;

		MoveTo(rect.X, rect.Y);
		LineTo(right, rect.Y);
		LineTo(right, bottom);
		LineTo(rect.X, bottom);
		Close();
		return *this;
	}

	auto Path::AddRRect(const RRect& rrect) -> Path&
	{
		if (rrect.Rect.IsEmpty())
		{
			return *this;
		}

		const auto& rect = rrect.Rect;
		CornerRadii radii = effectiveRadii(rect, rrect.Radii);
		if (!radii.HasRadius())
		{
			return AddRect(rect);
		}

		float left = rect.X;
		float top = rect.Y;
		float right = rect.X + rect.Width;
		float bottom = rect.Y + rect.Height;

		auto corner = [this](Vector2 start, Vector2 vertex, Vector2 end) -> void
		{
			Vector2 c1{
				.X = start.X + ((vertex.X - start.X) * Kappa),
				.Y = start.Y + ((vertex.Y - start.Y) * Kappa),
			};
			Vector2 c2{
				.X = end.X + ((vertex.X - end.X) * Kappa),
				.Y = end.Y + ((vertex.Y - end.Y) * Kappa),
			};
			CubicTo(c1.X, c1.Y, c2.X, c2.Y, end.X, end.Y);
		};

		MoveTo(left + radii.TopLeft, top);
		LineTo(right - radii.TopRight, top);
		corner(
			{.X = right - radii.TopRight, .Y = top},
			{.X = right, .Y = top},
			{.X = right, .Y = top + radii.TopRight}
		);
		LineTo(right, bottom - radii.BottomRight);
		corner(
			{.X = right, .Y = bottom - radii.BottomRight},
			{.X = right, .Y = bottom},
			{.X = right - radii.BottomRight, .Y = bottom}
		);
		LineTo(left + radii.BottomLeft, bottom);
		corner(
			{.X = left + radii.BottomLeft, .Y = bottom},
			{.X = left, .Y = bottom},
			{.X = left, .Y = bottom - radii.BottomLeft}
		);
		LineTo(left, top + radii.TopLeft);
		corner(
			{.X = left, .Y = top + radii.TopLeft},
			{.X = left, .Y = top},
			{.X = left + radii.TopLeft, .Y = top}
		);
		Close();
		return *this;
	}

	auto Path::AddOval(const Rectangle& rect) -> Path&
	{
		if (rect.IsEmpty())
		{
			return *this;
		}

		float rx = rect.Width * 0.5F;
		float ry = rect.Height * 0.5F;
		float cx = rect.X + rx;
		float cy = rect.Y + ry;
		float kx = rx * Kappa;
		float ky = ry * Kappa;

		float left = cx - rx;
		float right = cx + rx;
		float top = cy - ry;
		float bottom = cy + ry;

		MoveTo(cx, top);
		CubicTo(cx + kx, top, right, cy - ky, right, cy);
		CubicTo(right, cy + ky, cx + kx, bottom, cx, bottom);
		CubicTo(cx - kx, bottom, left, cy + ky, left, cy);
		CubicTo(left, cy - ky, cx - kx, top, cx, top);
		Close();
		return *this;
	}

	void Path::Reset()
	{
		_points.clear();
	}

	void Path::Truncate(std::size_t count)
	{
		if (count < _points.size())
		{
			_points.resize(count);
		}
	}

	auto Path::operator==(const Path& other) const -> bool
	{
		return Fill == other.Fill && _points == other._points;
	}

	auto Path::Bounds() const -> Rectangle
	{
		if (_points.empty())
		{
			return {};
		}

		float minX = std::numeric_limits<float>::max();
		float minY = std::numeric_limits<float>::max();
		float maxX = std::numeric_limits<float>::lowest();
		float maxY = std::numeric_limits<float>::lowest();

		for (const auto& point : _points)
		{
			int count = point.Verb == PathVerb::Cubic
							? 3
							: (point.Verb == PathVerb::Quad ? 2 : 1);
			if (point.Verb == PathVerb::Close)
			{
				continue;
			}

			for (int i = 0; i < count; i++)
			{
				minX = std::min(minX, point.P[i].X);
				minY = std::min(minY, point.P[i].Y);
				maxX = std::max(maxX, point.P[i].X);
				maxY = std::max(maxY, point.P[i].Y);
			}
		}

		return {
			.X = minX,
			.Y = minY,
			.Width = maxX - minX,
			.Height = maxY - minY,
		};
	}

	auto Path::CurrentPoint() const -> Vector2
	{
		if (_points.empty())
		{
			return {};
		}

		std::size_t end = _points.size();
		bool closed = false;
		while (end > 0 && _points[end - 1].Verb == PathVerb::Close)
		{
			closed = true;
			--end;
		}

		if (!closed)
		{
			return endPoint(_points[end - 1]);
		}

		for (std::size_t i = end; i > 0; --i)
		{
			if (_points[i - 1].Verb == PathVerb::Move)
			{
				return _points[i - 1].P[0];
			}
		}

		return {};
	}
}
