#include "behaviors/Motion.h"
#include "anim/Timeline.h"
#include "core/Context.h"
#include "core/Hooks.h"
#include "core/Node.h"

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

	struct Presence::State
	{
		bool Present = false;
		bool Open = false;
		bool Holding = false;
		bool Exiting = false;
		float Progress = 0.0F;
		std::ptrdiff_t SiblingIndex = -1;
		mocca::detail::NodeId NodeId = 0;
		mocca::detail::Node* Node = nullptr;
		std::function<void()> OnExitComplete;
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
		auto& frame = mocca::detail::currentFrame();

		frame.WantsZombie = true;

		auto slot = mocca::useRef<std::shared_ptr<Presence::State>>();
		if (slot.Current == nullptr)
		{
			slot.Current = std::make_shared<Presence::State>();
		}

		auto state = slot.Current;
		state->Open = options.Present;
		state->OnExitComplete = options.OnExitComplete;

		auto* ctx = mocca::useContext();
		mocca::detail::Node* node = ctx != nullptr
										? ctx->FindNodeById(frame.Component)
										: nullptr;
		state->NodeId = frame.Component;
		if (node != nullptr)
		{
			state->Node = node;
			state->SiblingIndex = static_cast<std::ptrdiff_t>(
				node->SiblingOrder
			);
		}

		bool exiting = !options.Present && state->Present;
		float target = options.Present ? 1.0F : 0.0F;
		float duration = options.Present ? options.EnterDuration
										 : options.ExitDuration;
		anim::Curve curve = options.Present ? options.Curve : options.ExitCurve;

		float delay = 0.0F;
		if (exiting)
		{
			auto index = state->SiblingIndex >= 0
							 ? static_cast<std::size_t>(state->SiblingIndex)
							 : 0U;
			delay = options.ExitDelay +
					anim::stagger(index, options.ExitStagger);
		}

		auto completeExit = [state]() -> void
		{
			if (!state->Present || state->Open)
			{
				return;
			}
			state->Present = false;
			state->Exiting = false;
			if (state->Holding)
			{
				if (state->Node != nullptr)
				{
					state->Node->AddZombieHold(-1);
				}
				else if (auto* ctx = mocca::useContext(); ctx != nullptr)
				{
					if (auto* node = ctx->FindNodeById(state->NodeId);
						node != nullptr)
					{
						node->AddZombieHold(-1);
					}
				}
				state->Holding = false;
			}
			auto callback = std::move(state->OnExitComplete);
			state->OnExitComplete = nullptr;
			if (callback)
			{
				callback();
			}
		};

		mocca::AnimationOptions animOptions;
		animOptions.Curve = curve;
		animOptions.Duration = duration;
		animOptions.Delay = delay;
		if (exiting)
		{
			animOptions.OnComplete = completeExit;
		}

		auto [value, control] = mocca::useAnimation<float>(target, animOptions);

		state->Progress = value;

		if (options.Present)
		{
			state->Present = true;
			state->Exiting = false;
		}
		else if (state->Present)
		{
			state->Exiting = true;
			if (!control.IsActive())
			{
				completeExit();
			}
		}
		else
		{
			state->Exiting = false;
		}

		if (node != nullptr)
		{
			if (state->Present && !state->Holding)
			{
				node->AddZombieHold();
				state->Holding = true;
			}
			else if (!state->Present && state->Holding)
			{
				node->AddZombieHold(-1);
				state->Holding = false;
			}
		}

		return Presence{state};
	}
}
