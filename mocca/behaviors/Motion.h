#pragma once
#include "anim/Curve.h"
#include "anim/Presets.h"
#include <memory>

namespace mocca::behaviors
{
	struct SurfacePresenceOptions
	{
		bool Present = false;
		float EnterDuration = 0.15F;
		float ExitDuration = 0.10F;
		anim::Curve Curve = anim::presets::springs::Smooth;
	};

	class SurfacePresence
	{
	public:
		SurfacePresence() = default;

		[[nodiscard]] auto IsPresent() const -> bool;
		[[nodiscard]] auto IsOpen() const -> bool;
		[[nodiscard]] auto IsExiting() const -> bool;
		[[nodiscard]] auto Progress() const -> float;

	private:
		struct State;

		explicit SurfacePresence(std::shared_ptr<State> state)
			: _state(std::move(state))
		{
		}

		friend auto useSurfacePresence(SurfacePresenceOptions options)
			-> SurfacePresence;

		std::shared_ptr<State> _state;
	};

	auto useSurfacePresence(SurfacePresenceOptions options = {})
		-> SurfacePresence;

	struct PresenceOptions
	{
		bool Present = false;
		float EnterDuration = 0.15F;
		float ExitDuration = 0.10F;
		anim::Curve Curve = anim::presets::springs::Smooth;
	};

	class Presence
	{
	public:
		Presence() = default;

		[[nodiscard]] auto IsPresent() const -> bool;
		[[nodiscard]] auto IsOpen() const -> bool;
		[[nodiscard]] auto IsExiting() const -> bool;
		[[nodiscard]] auto Progress() const -> float;

	private:
		struct State;

		explicit Presence(std::shared_ptr<State> state)
			: _state(std::move(state))
		{
		}

		friend auto usePresence(PresenceOptions options) -> Presence;

		std::shared_ptr<State> _state;
	};

	auto usePresence(PresenceOptions options = {}) -> Presence;
}
