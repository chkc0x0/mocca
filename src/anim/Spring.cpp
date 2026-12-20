#include "anim/Spring.h"
#include <algorithm>
#include <cmath>

namespace mocca::anim
{
	constexpr float MinThreshold = 1e-9F;

	auto solveExpSum(float c1, float r1, float c2, float r2, float threshold)
		-> float
	{
		if (c1 == 0.0F && c2 == 0.0F)
		{
			return 0.0F;
		}

		auto bound = [&](float t) -> double
		{
			return (static_cast<double>(c1) *
					std::exp(static_cast<double>(r1) * t)) +
				   (static_cast<double>(c2) *
					std::exp(static_cast<double>(r2) * t));
		};

		float limit = std::max(threshold, MinThreshold);
		if (bound(0.0F) <= static_cast<double>(limit))
		{
			return 0.0F;
		}

		float hi = 1.0F / std::max(-std::max(r1, r2), 1e-3F);
		for (int i = 0; i < 64 && bound(hi) > static_cast<double>(limit); ++i)
		{
			hi *= 2.0F;
		}

		float lo = 0.0F;
		for (int i = 0; i < 48; ++i)
		{
			float mid = 0.5F * (lo + hi);
			if (bound(mid) > static_cast<double>(limit))
			{
				lo = mid;
			}
			else
			{
				hi = mid;
			}
		}
		return hi;
	}

	auto solveDecay(float a, float b, float w, float threshold) -> float
	{
		if (a == 0.0F && b == 0.0F)
		{
			return 0.0F;
		}

		auto bound = [&](float t) -> double
		{
			return (static_cast<double>(a) + (static_cast<double>(b) * t)) *
				   std::exp(-static_cast<double>(w) * t);
		};

		float limit = std::max(threshold, MinThreshold);

		float peak = 0.0F;
		if (b > 0.0F)
		{
			peak = std::max(0.0F, (b - (w * a)) / (w * b));
		}
		if (bound(peak) <= static_cast<double>(limit))
		{
			return peak;
		}

		float hi = std::max(peak, 0.0F) + (1.0F / std::max(w, 1e-3F));
		for (int i = 0; i < 64 && bound(hi) > static_cast<double>(limit); ++i)
		{
			hi *= 2.0F;
		}

		float lo = peak;
		for (int i = 0; i < 48; ++i)
		{
			float mid = 0.5F * (lo + hi);
			if (bound(mid) > static_cast<double>(limit))
			{
				lo = mid;
			}
			else
			{
				hi = mid;
			}
		}
		return hi;
	}

	auto SpringSampler::Create(
		const Curve& curve,
		float from,
		float to,
		float velocity
	) -> SpringSampler
	{
		SpringSampler sampler;
		sampler._target = to;

		float stiffness = curve.P1 > 0.0F ? curve.P1 : 180.0F;
		float damping = curve.P2 > 0.0F ? curve.P2 : 20.0F;
		float mass = curve.P3 > 0.0F ? curve.P3 : 1.0F;

		double w0 = std::sqrt(
			static_cast<double>(stiffness) / static_cast<double>(mass)
		);
		double zeta = static_cast<double>(damping) /
					  (2.0 * std::sqrt(static_cast<double>(stiffness) * mass));

		sampler._w0 = static_cast<float>(w0);
		sampler._zeta = static_cast<float>(zeta);
		sampler._y0 = from - to;
		sampler._v0 = velocity;

		if (zeta < 1.0 - 1e-4)
		{
			double wd = w0 * std::sqrt(std::max(0.0, 1.0 - (zeta * zeta)));
			if (wd < 1e-4 * w0)
			{
				sampler._damping = Damping::Critical;
				sampler._a = sampler._y0;
				sampler._b = static_cast<float>(
					static_cast<double>(velocity) + (w0 * sampler._y0)
				);
			}
			else
			{
				sampler._damping = Damping::Under;
				sampler._wd = static_cast<float>(wd);
				sampler._a = sampler._y0;
				sampler._b = static_cast<float>(
					(static_cast<double>(velocity) +
					 (zeta * w0 * sampler._y0)) /
					wd
				);
			}
		}
		else if (zeta <= 1.0 + 1e-4)
		{
			sampler._damping = Damping::Critical;
			sampler._a = sampler._y0;
			sampler._b = static_cast<float>(
				static_cast<double>(velocity) + (w0 * sampler._y0)
			);
		}
		else
		{
			double s = std::sqrt((zeta * zeta) - 1.0);
			double r1 = -w0 * (zeta - s);
			double r2 = -w0 * (zeta + s);
			double y0 = sampler._y0;
			double v0 = velocity;
			sampler._damping = Damping::Over;
			sampler._r1 = static_cast<float>(r1);
			sampler._r2 = static_cast<float>(r2);
			sampler._a = static_cast<float>((v0 - (r2 * y0)) / (r1 - r2));
			sampler._b = static_cast<float>(((r1 * y0) - v0) / (r1 - r2));
		}

		return sampler;
	}

	auto SpringSampler::Position(float t) const -> float
	{
		if (t <= 0.0F)
		{
			return _target + _y0;
		}

		double time = t;
		double y = 0.0;
		switch (_damping)
		{
		case Damping::Under:
		{
			double alpha = static_cast<double>(_zeta) * _w0;
			double decay = std::exp(-alpha * time);
			double angle = static_cast<double>(_wd) * time;
			y = decay * ((static_cast<double>(_a) * std::cos(angle)) +
						 (static_cast<double>(_b) * std::sin(angle)));
			break;
		}
		case Damping::Critical:
			y = (static_cast<double>(_a) + (static_cast<double>(_b) * time)) *
				std::exp(-static_cast<double>(_w0) * time);
			break;
		case Damping::Over:
			y = (static_cast<double>(_a) *
				 std::exp(static_cast<double>(_r1) * time)) +
				(static_cast<double>(_b) *
				 std::exp(static_cast<double>(_r2) * time));
			break;
		}
		return static_cast<float>(static_cast<double>(_target) + y);
	}

	auto SpringSampler::Velocity(float t) const -> float
	{
		if (t <= 0.0F)
		{
			return _v0;
		}

		double time = t;
		double v = 0.0;
		switch (_damping)
		{
		case Damping::Under:
		{
			double alpha = static_cast<double>(_zeta) * _w0;
			double decay = std::exp(-alpha * time);
			double angle = static_cast<double>(_wd) * time;
			double wd = _wd;
			double c1 = (-alpha * _a) + (static_cast<double>(_b) * wd);
			double c2 = (-alpha * _b) - (static_cast<double>(_a) * wd);
			v = decay * ((c1 * std::cos(angle)) + (c2 * std::sin(angle)));
			break;
		}
		case Damping::Critical:
		{
			double decay = std::exp(-static_cast<double>(_w0) * time);
			double c1 = static_cast<double>(_b) -
						(static_cast<double>(_w0) * _a);
			double c2 = static_cast<double>(_w0) * _b;
			v = decay * (c1 - (c2 * time));
			break;
		}
		case Damping::Over:
			v = (static_cast<double>(_a) * _r1 *
				 std::exp(static_cast<double>(_r1) * time)) +
				(static_cast<double>(_b) * _r2 *
				 std::exp(static_cast<double>(_r2) * time));
			break;
		}
		return static_cast<float>(v);
	}

	auto SpringSampler::Settled(float t, float restDelta, float restSpeed) const
		-> bool
	{
		return std::abs(_target - Position(t)) < restDelta &&
			   std::abs(Velocity(t)) < restSpeed;
	}

	auto SpringSampler::Duration(float restDelta, float restSpeed) const
		-> float
	{
		float delta = std::max(restDelta, MinThreshold);
		float speed = std::max(restSpeed, MinThreshold);

		switch (_damping)
		{
		case Damping::Under:
		{
			double alpha = static_cast<double>(_zeta) * _w0;
			if (alpha <= 0.0)
			{
				return 0.0F;
			}
			double wd = _wd;
			double yAmp = std::sqrt(
				(static_cast<double>(_a) * _a) + (static_cast<double>(_b) * _b)
			);
			double c1 = (-alpha * _a) + (static_cast<double>(_b) * wd);
			double c2 = (-alpha * _b) - (static_cast<double>(_a) * wd);
			double vAmp = std::sqrt((c1 * c1) + (c2 * c2));
			double ty = yAmp <= delta ? 0.0 : std::log(yAmp / delta) / alpha;
			double tv = vAmp <= speed ? 0.0 : std::log(vAmp / speed) / alpha;
			return static_cast<float>(std::max(ty, tv));
		}
		case Damping::Critical:
		{
			float ty = solveDecay(std::abs(_a), std::abs(_b), _w0, delta);
			auto c1 = static_cast<float>(std::abs(
				(static_cast<double>(_b) - (static_cast<double>(_w0) * _a))
			));
			auto c2 = static_cast<float>(
				std::abs(static_cast<double>(_w0) * _b)
			);
			float tv = solveDecay(c1, c2, _w0, speed);
			return std::max(ty, tv);
		}
		case Damping::Over:
		{
			float ty = solveExpSum(std::abs(_a), _r1, std::abs(_b), _r2, delta);
			float tv = solveExpSum(
				std::abs(_a * _r1),
				_r1,
				std::abs(_b * _r2),
				_r2,
				speed
			);
			return std::max(ty, tv);
		}
		}
		return 0.0F;
	}

	auto springDuration(const Curve& curve, float restDelta, float restSpeed)
		-> float
	{
		return SpringSampler::Create(curve, 0.0F, 1.0F, 0.0F)
			.Duration(restDelta, restSpeed);
	}
}
