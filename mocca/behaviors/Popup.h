#pragma once
#include "anim/Curve.h"
#include "anim/Presets.h"
#include "behaviors/Placement.h"
#include "behaviors/State.h"
#include "core/Element.h"
#include "core/NodeRef.h"
#include "utils/Math.h"
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>

namespace mocca
{
	class Surface;
	enum class SurfaceCloseReason : char;
}

namespace mocca::behaviors
{
	struct PopupOptions
	{
		std::optional<bool> Open;
		bool DefaultOpen = false;
		std::function<void(bool, ChangeDetails&)> OnOpenChange;

		NodeRef* Trigger = nullptr;
		ComponentFn Content;

		bool Modal = false;
		bool DismissOnEscape = true;
		bool DismissOnOutsidePress = true;
		bool DismissOnScroll = false;

		PopupPlacement Placement{};
		PopupOffset Offset{};
		float Padding = 8.0F;
		float MaxWidth = 0.0F;
		float MaxHeight = 0.0F;
		bool Flip = true;
		bool Shift = true;

		int Layer = 100;
		NodeRef* InitialFocus = nullptr;
		bool AutoFocus = false;

		// ignored for springs of course. so like, most of the stuff unless you override it i guess
		float EnterDuration = 0.15F;
		float ExitDuration = 0.10F;
		anim::Curve Curve = anim::presets::springs::Lively2;
	};

	class Popup
	{
	public:
		Popup() = default;

		[[nodiscard]] auto IsOpen() const -> bool;
		[[nodiscard]] auto GetSurface() const -> class Surface*;
		[[nodiscard]] auto AnchorRect() const -> Rectangle;
		[[nodiscard]] auto Placement() const -> const PopupPlacementResult&;

		void Open();
		void Close(ChangeReason reason = ChangeReason::Programmatic);
		void Toggle();
		void Reposition();

	private:
		struct State;

		explicit Popup(std::shared_ptr<State> state) : _state(std::move(state))
		{
		}

		static void Apply(class Surface* surface, State& state);
		static void CreateSurface(const std::shared_ptr<State>& state);
		static void FocusContent(State& state);
		static void TrackRoot(State& state);
		[[nodiscard]] static auto RenderRootContent(State& state) -> Element;
		[[nodiscard]] static auto ContentStyle(State& state)
			-> styles::StyleList;
		[[nodiscard]] static auto FlagsFor(const State& state) -> std::uint64_t;
		[[nodiscard]] static auto HandleCloseRequest(
			State& state,
			class Surface& closing,
			SurfaceCloseReason reason
		) -> bool;

		friend auto usePopup(PopupOptions options) -> Popup;

		std::shared_ptr<State> _state;
	};

	auto usePopup(PopupOptions options) -> Popup;
}
