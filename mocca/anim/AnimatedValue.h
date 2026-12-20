#pragma once
#include "Easing.h"
#include "Timeline.h"

namespace mocca::anim
{
	template <typename T> struct AnimatedValue : Track<T>
	{
	public:
		T From{};
		T Target{};
		float InitialVelocity = 0.0F;
		Curve Easing{};
		EasingFn EasingFunction;
		bool Initialized = false;

		[[nodiscard]] auto Settled() const -> bool
		{
			return !this->Active;
		}

		[[nodiscard]] auto Simulated() const -> T
		{
			return this->Value;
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

			if (carried == 0.0F && this->Active && EasingFunction == nullptr &&
				Easing.Kind == CurveKind::Spring &&
				easing.Kind == CurveKind::Spring)
			{
				float oldDelta = delta(From, Target);
				float newDelta = delta(this->Value, target);
				if (oldDelta != 0.0F && newDelta != 0.0F)
				{
					carried = this->Spring.Velocity * (oldDelta / newDelta);
				}
			}

			InitialVelocity = 0.0F;
			From = this->Value;
			Target = target;
			Easing = easing;
			EasingFunction = nullptr;
			_configure(duration, ::mocca::anim::Easing(easing), carried);
		}

		auto StartWithOptions(
			const T& target,
			float duration,
			const Curve& easing,
			float delay,
			std::int32_t repeat,
			::mocca::anim::RepeatType repeatType,
			float repeatDelay,
			float initialVelocity = 0.0F
		) -> void
		{
			float carried = initialVelocity != 0.0F ? initialVelocity
													: InitialVelocity;

			if (carried == 0.0F && this->Active && EasingFunction == nullptr &&
				Easing.Kind == CurveKind::Spring &&
				easing.Kind == CurveKind::Spring)
			{
				float oldDelta = delta(From, Target);
				float newDelta = delta(this->Value, target);
				if (oldDelta != 0.0F && newDelta != 0.0F)
				{
					carried = this->Spring.Velocity * (oldDelta / newDelta);
				}
			}

			InitialVelocity = 0.0F;
			From = this->Value;
			Target = target;
			Easing = easing;
			EasingFunction = nullptr;
			_configure(
				duration,
				::mocca::anim::Easing(easing),
				carried,
				delay,
				repeat,
				repeatType,
				repeatDelay
			);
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
			From = this->Value;
			Target = target;
			Easing = Curve{};
			EasingFunction = std::move(easing);
			_configure(duration, ::mocca::anim::Easing(EasingFunction), 0.0F);
		}

		auto Jump(const T& value) -> void
		{
			From = value;
			Target = value;
			this->Duration = 0.0F;
			Easing = Curve{};
			EasingFunction = nullptr;
			InitialVelocity = 0.0F;
			Initialized = true;
			this->Keyframes.clear();
			this->Times.clear();
			this->SegmentEasings.clear();
			Track<T>::Jump(value);
		}

		auto Advance(float dt) -> void
		{
			if (!this->Active)
			{
				return;
			}
			if (EasingFunction != nullptr)
			{
				this->Options.Easing = ::mocca::anim::Easing(EasingFunction);
			}
			else
			{
				this->Options.Easing = ::mocca::anim::Easing(Easing);
			}
			Track<T>::Advance(dt, 1.0F);
		}

	private:
		auto _configure(
			float duration,
			const ::mocca::anim::Easing& easing,
			float initialVelocity,
			float delay = 0.0F,
			std::int32_t repeat = 0,
			RepeatType repeatType = RepeatType::Loop,
			float repeatDelay = 0.0F
		) -> void
		{
			this->Keyframes = {From, Target};
			this->Times.clear();
			this->SegmentEasings.clear();
			this->Duration = duration;
			this->Options.Delay = delay;
			this->Options.Repeat = repeat;
			this->Options.RepeatType = repeatType;
			this->Options.RepeatDelay = repeatDelay;
			this->Options.Easing = easing;
			this->Options.InitialVelocity = initialVelocity;
			this->Options.RestDelta = 1e-3F;
			this->Options.RestSpeed = 1e-3F;
			Track<T>::Start(From);
		}
	};
}
