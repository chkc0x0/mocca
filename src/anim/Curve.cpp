#include "anim/Curve.h"
#include <algorithm>
#include <cmath>

namespace mocca::anim
{
	auto sampleSteps(const Curve& curve, float x) -> float
	{
		float n = std::max(curve.P1, 1.0F);
		auto jump = static_cast<StepJump>(static_cast<int>(curve.P2 + 0.5F));
		if (jump == StepJump::None)
		{
			n = std::max(n, 2.0F);
		}

		if (x <= 0.0F)
		{
			if (jump == StepJump::Start)
			{
				return 1.0F / n;
			}
			if (jump == StepJump::Both)
			{
				return 1.0F / (n + 1.0F);
			}
			return 0.0F;
		}
		if (x >= 1.0F)
		{
			return 1.0F;
		}

		float scaled = std::floor(x * n);
		switch (jump)
		{
		case StepJump::Start:
			return std::min(scaled + 1.0F, n) / n;
		case StepJump::None:
			return std::min(scaled, n - 1.0F) / (n - 1.0F);
		case StepJump::Both:
			return std::min(scaled + 1.0F, n) / (n + 1.0F);
		case StepJump::End:
		default:
			return scaled / n;
		}
	}

	auto sample(const Curve& curve, float x) -> float
	{
		if (curve.Kind == CurveKind::Steps)
		{
			return sampleSteps(curve, x);
		}
		if (curve.Kind != CurveKind::Bezier)
		{
			return x;
		}
		if (x <= 0.0F)
		{
			return 0.0F;
		}
		if (x >= 1.0F)
		{
			return 1.0F;
		}

		float t = x;
		for (int i = 0; i < 8; ++i)
		{
			float slope = detail::cubicSlope(t, curve.P1, curve.P3);
			if (std::abs(slope) < 1e-6F)
			{
				break;
			}
			float error = detail::cubicAt(t, curve.P1, curve.P3) - x;
			t -= error / slope;
		}

		if (t < 0.0F || t > 1.0F)
		{
			float lo = 0.0F;
			float hi = 1.0F;
			for (int i = 0; i < 24; ++i)
			{
				float mid = 0.5F * (lo + hi);
				if (detail::cubicAt(mid, curve.P1, curve.P3) < x)
				{
					lo = mid;
				}
				else
				{
					hi = mid;
				}
			}
			t = 0.5F * (lo + hi);
		}

		return detail::cubicAt(t, curve.P2, curve.P4);
	}
}
