#include "behaviors/Motion.h"
#include "core/Hooks.h"
#include <cmath>

namespace mocca::behaviors
{
	struct Presence::State
	{
		bool Present = false;
		bool Open = false;
		float Progress = 0.0F;
	};

	auto Presence::IsPresent() const -> bool
	{
		return _state != nullptr && _state->Present;
	}

	auto Presence::IsOpen() const -> bool
	{
		return _state != nullptr && _state->Open;
	}

	auto Presence::IsExiting() const -> bool
	{
		return IsPresent() && !IsOpen();
	}

	auto Presence::Progress() const -> float
	{
		return _state != nullptr ? _state->Progress : 0.0F;
	}

	auto usePresence(PresenceOptions options) -> Presence
	{
		auto slot = mocca::useRef<std::shared_ptr<Presence::State>>();
		if (slot.Current == nullptr)
		{
			slot.Current = std::make_shared<Presence::State>();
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

		return Presence{state};
	}
}
