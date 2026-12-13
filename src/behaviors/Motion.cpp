#include "behaviors/Motion.h"
#include "core/Hooks.h"
#include <cmath>

namespace mocca::behaviors
{
	struct SurfacePresence::State
	{
		bool Present = false;
		bool Open = false;
		float Progress = 0.0F;
	};

	auto SurfacePresence::IsPresent() const -> bool
	{
		return _state != nullptr && _state->Present;
	}

	auto SurfacePresence::IsOpen() const -> bool
	{
		return _state != nullptr && _state->Open;
	}

	auto SurfacePresence::IsExiting() const -> bool
	{
		return IsPresent() && !IsOpen();
	}

	auto SurfacePresence::Progress() const -> float
	{
		return _state != nullptr ? _state->Progress : 0.0F;
	}

	auto useSurfacePresence(SurfacePresenceOptions options) -> SurfacePresence
	{
		auto slot = mocca::useRef<std::shared_ptr<SurfacePresence::State>>();
		if (slot.Current == nullptr)
		{
			slot.Current = std::make_shared<SurfacePresence::State>();
		}

		auto state = slot.Current;
		state->Open = options.Present;

		float target = options.Present ? 1.0F : 0.0F;
		float duration = options.Present ? options.EnterDuration
										 : options.ExitDuration;

		auto [value, control] =
			mocca::useAnimation<float>(target, options.Curve, duration);

		state->Progress = value;

		constexpr float Epsilon = 0.001F;

		if (options.Present)
		{
			state->Present = true;
		}
		else if (state->Present && value <= Epsilon)
		{
			state->Present = false;
		}

		return SurfacePresence{state};
	}
}
