#pragma once
#include "Curve.h"
#include "Interpolate.h"
#include "Spring.h"
#include <algorithm>
#include <functional>

namespace mocca::anim
{
	using EasingFn = std::function<float(float)>;

	template <typename T> struct AnimatedValue
	{
	public:
		T From{};
		T Value{};
		T Target{};
		float Elapsed = 0.0F;
		float Duration = 0.0F;
		float Progress = 0.0F;
		Curve Easing{};
		EasingFn EasingFunction;
		float InitialVelocity = 0.0F;
		SpringState Spring{};
		bool Active = false;
		bool Initialized = false;

		[[nodiscard]] auto Settled() const -> bool
		{
			if (!Active)
			{
				return true;
			}
			if (EasingFunction == nullptr && Easing.Kind == CurveKind::Spring)
			{
				return springSettled(Progress, 1.0F, Spring);
			}
			return Elapsed >= Duration;
		}

		[[nodiscard]] auto Simulated() const -> T
		{
			if (!Active)
			{
				return Value;
			}
			if (EasingFunction == nullptr && Easing.Kind == CurveKind::Spring)
			{
				return interpolate(From, Target, Progress);
			}
			float t = Duration > 0.0F ? std::min(Elapsed / Duration, 1.0F)
									  : 1.0F;
			float eased = EasingFunction != nullptr ? EasingFunction(t)
													: sample(Easing, t);
			return interpolate(From, Target, eased);
		}

		auto Start(
			const T& target,
			float duration,
			const Curve& easing,
			float initialVelocity = 0.0F
		) -> void
		{
			float carried = initialVelocity != 0.0F ? initialVelocity
													: InitialVelocity;

			if (carried == 0.0F && Active && EasingFunction == nullptr &&
				Easing.Kind == CurveKind::Spring &&
				easing.Kind == CurveKind::Spring)
			{
				float oldDelta = delta(From, Target);
				float newDelta = delta(Value, target);
				if (oldDelta != 0.0F && newDelta != 0.0F)
				{
					carried = Spring.Velocity * (oldDelta / newDelta);
				}
			}

			InitialVelocity = 0.0F;
			From = Value;
			Target = target;
			Duration = duration;
			Easing = easing;
			EasingFunction = nullptr;
			Elapsed = 0.0F;
			Progress = 0.0F;
			Spring = {};
			if (easing.Kind == CurveKind::Spring)
			{
				Spring.Velocity = carried;
			}
			Active = true;
		}

		auto Start(
			const T& target,
			float duration,
			EasingFn easing,
			float initialVelocity = 0.0F
		) -> void
		{
			(void)initialVelocity;
			InitialVelocity = 0.0F;
			From = Value;
			Target = target;
			Duration = duration;
			Easing = Curve{};
			EasingFunction = std::move(easing);
			Elapsed = 0.0F;
			Progress = 0.0F;
			Spring = {};
			Active = true;
		}

		auto Jump(const T& value) -> void
		{
			From = value;
			Value = value;
			Target = value;
			Elapsed = 0.0F;
			Duration = 0.0F;
			Progress = 0.0F;
			Spring = {};
			EasingFunction = nullptr;
			InitialVelocity = 0.0F;
			Active = false;
			Initialized = true;
		}

		auto Advance(float dt) -> void
		{
			if (!Active)
			{
				return;
			}

			if (EasingFunction == nullptr && Easing.Kind == CurveKind::Spring)
			{
				Progress = springStep(Progress, 1.0F, Spring, Easing, dt);
				if (Settled())
				{
					Progress = 1.0F;
					Active = false;
				}
				Value = interpolate(From, Target, Progress);
				return;
			}

			Elapsed += dt;
			float t = Duration > 0.0F ? std::min(Elapsed / Duration, 1.0F)
									  : 1.0F;
			float eased = EasingFunction != nullptr ? EasingFunction(t)
													: sample(Easing, t);
			Value = interpolate(From, Target, eased);
			if (Elapsed >= Duration)
			{
				Value = Target;
				Active = false;
			}
		}
	};
}
