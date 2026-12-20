#pragma once
#include "Curve.h"
#include <cmath>
#include <cstdint>

namespace mocca::anim
{
	struct SpringState
	{
	public:
		float Velocity = 0.0F;
		float Elapsed = 0.0F;
		float RestDelta = 1e-3F;
		float RestSpeed = 1e-3F;

		float StartValue = 0.0F;
		float StartVelocity = 0.0F;
		float StartTarget = 0.0F;
		bool Anchored = false;

		auto Reset(float velocity = 0.0F) -> void
		{
			*this = {};
			Velocity = velocity;
		}
	};

	class SpringSampler
	{
	public:
		static auto
		Create(const Curve& curve, float from, float to, float velocity = 0.0F)
			-> SpringSampler;

		[[nodiscard]] auto Position(float t) const -> float;
		[[nodiscard]] auto Velocity(float t) const -> float;
		[[nodiscard]] auto
		Settled(float t, float restDelta, float restSpeed) const -> bool;
		[[nodiscard]] auto Duration(
			float restDelta = 1e-3F,
			float restSpeed = 1e-3F
		) const -> float;

	private:
		enum class Damping : std::uint8_t
		{
			Under = 0,
			Critical = 1,
			Over = 2,
		};

		Damping _damping = Damping::Critical;
		float _target = 0.0F;
		float _w0 = 0.0F;
		float _zeta = 0.0F;
		float _wd = 0.0F;
		float _y0 = 0.0F;
		float _v0 = 0.0F;
		float _a = 0.0F;
		float _b = 0.0F;
		float _r1 = 0.0F;
		float _r2 = 0.0F;
	};

	inline auto springStep(
		float value,
		float target,
		SpringState& state,
		const Curve& curve,
		float dt
	) -> float
	{
		if (dt <= 0.0F)
		{
			return value;
		}

		if (!state.Anchored || state.StartTarget != target)
		{
			state.StartValue = value;
			state.StartVelocity = state.Velocity;
			state.StartTarget = target;
			state.Elapsed = 0.0F;
			state.Anchored = true;
		}

		state.Elapsed += dt;

		SpringSampler sampler = SpringSampler::Create(
			curve,
			state.StartValue,
			state.StartTarget,
			state.StartVelocity
		);

		state.Velocity = sampler.Velocity(state.Elapsed);
		return sampler.Position(state.Elapsed);
	}

	inline auto
	springSettled(float value, float target, const SpringState& state) -> bool
	{
		return std::abs(target - value) < state.RestDelta &&
			   std::abs(state.Velocity) < state.RestSpeed;
	}

	auto springDuration(
		const Curve& curve,
		float restDelta = 1e-3F,
		float restSpeed = 1e-3F
	) -> float;
}
