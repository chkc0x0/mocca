#include "behaviors/Popup.h"
#include "behaviors/Motion.h"
#include "core/Application.h"
#include "core/Hooks.h"
#include "core/Node.h"
#include "core/Surface.h"
#include "style/StyleBuilder.h"
#include "style/StyleHelpers.h"
#include <memory>
#include <utility>

namespace mocca::behaviors
{
	auto transformOriginForSide(PopupSide side) -> styles::Vector2Length
	{
		using namespace mocca::styles;

		auto percentLength = [](float v) -> Length
		{ return {LengthUnit::Percent, v}; };

		switch (side)
		{
		case PopupSide::Bottom:
			return {.X = percentLength(50.0F), .Y = percentLength(0.0F)};
		case PopupSide::Top:
			return {.X = percentLength(50.0F), .Y = percentLength(100.0F)};
		case PopupSide::Right:
			return {.X = percentLength(0.0F), .Y = percentLength(50.0F)};
		case PopupSide::Left:
			return {.X = percentLength(100.0F), .Y = percentLength(50.0F)};
		}

		return {.X = percentLength(50.0F), .Y = percentLength(50.0F)};
	}

	struct Popup::State
	{
		std::optional<ControllableState<bool>> Open;
		NodeRef* Trigger = nullptr;
		ComponentFn Content;
		bool Modal = false;
		bool DismissOnEscape = true;
		bool DismissOnOutsidePress = true;
		bool DismissOnScroll = false;
		PopupPlacementOptions Placement{};
		int Layer = 100;
		NodeRef* InitialFocus = nullptr;
		bool AutoFocus = false;
		float EnterDuration = 0.15F;
		float ExitDuration = 0.10F;
		anim::Curve Curve = anim::presets::springs::Lively2;
		float Progress = 1.0F;

		class Surface* SurfaceRef = nullptr;
		Rectangle Anchor{};
		PopupPlacementResult Result{};
	};

	auto reasonToChange(SurfaceCloseReason reason) -> ChangeReason
	{
		switch (reason)
		{
		case SurfaceCloseReason::Escape:
			return ChangeReason::Escape;
		case SurfaceCloseReason::OutsidePress:
		case SurfaceCloseReason::Scroll:
			return ChangeReason::OutsidePress;
		case SurfaceCloseReason::Programmatic:
			return ChangeReason::Programmatic;
		}

		return ChangeReason::Programmatic;
	}

	auto boundsOf(Surface* owner) -> Rectangle
	{
		if (owner == nullptr)
		{
			return {};
		}

		auto frame = owner->GetFrame();
		return {
			.X = 0.0F,
			.Y = 0.0F,
			.Width = frame.Width,
			.Height = frame.Height,
		};
	}

	auto Popup::IsOpen() const -> bool
	{
		return _state != nullptr && _state->Open.has_value() &&
			   _state->Open->Value();
	}

	auto Popup::GetSurface() const -> class Surface*
	{
		return _state != nullptr ? _state->SurfaceRef : nullptr;
	}

	auto Popup::AnchorRect() const -> Rectangle
	{
		return _state != nullptr ? _state->Anchor : Rectangle{};
	}

	auto Popup::Placement() const -> const PopupPlacementResult&
	{
		static const PopupPlacementResult Empty{};
		return _state != nullptr ? _state->Result : Empty;
	}

	void Popup::Apply(Surface* surface, State& state)
	{
		if (surface == nullptr || surface->GetState() != SurfaceState::Alive)
		{
			return;
		}

		auto* owner = surface->GetParent();
		auto bounds = boundsOf(owner);
		if (bounds.Width <= 0.0F || bounds.Height <= 0.0F)
		{
			return;
		}

		Rectangle anchor{};
		if (state.Trigger != nullptr && state.Trigger->Valid())
		{
			anchor = state.Trigger->Rect();
		}
		state.Anchor = anchor;

		auto content = surface->GetFrame();

		PopupPlacementOptions options = state.Placement;
		if (options.MaxWidth <= 0.0F)
		{
			options.MaxWidth = bounds.Width - (options.Padding * 2.0F);
		}
		if (options.MaxHeight <= 0.0F)
		{
			options.MaxHeight = bounds.Height - (options.Padding * 2.0F);
		}

		state.Result = computePopupPlacement(anchor, content, bounds, options);

		surface->SetFrame(state.Result.Frame);
	}

	void Popup::TrackRoot(State& state)
	{
		auto* surface = state.SurfaceRef;
		auto focused = mocca::useRef<bool>(false);

		mocca::useLayoutEffect(
			[&state, surface, focused]() mutable -> void
			{
				Popup::Apply(surface, state);

				if (focused.Current || !state.AutoFocus || surface == nullptr)
				{
					return;
				}

				focused.Current = true;
				Popup::FocusContent(state);
			}
		);
	}

	auto Popup::ContentStyle(State& state) -> styles::StyleList
	{
		styles::StyleList constraints;

		float maxWidth = state.Placement.MaxWidth;
		float maxHeight = state.Placement.MaxHeight;

		auto* owner = state.SurfaceRef != nullptr
						  ? state.SurfaceRef->GetParent()
						  : nullptr;

		if (owner != nullptr)
		{
			auto bounds = boundsOf(owner);
			float inset = state.Placement.Padding * 2.0F;

			if (maxWidth <= 0.0F)
			{
				maxWidth = bounds.Width - inset;
			}

			if (maxHeight <= 0.0F)
			{
				maxHeight = bounds.Height - inset;
			}
		}

		if (maxWidth > 0.0F)
		{
			constraints.Add(styles::MaxWidth(styles::px(maxWidth)));
		}

		if (maxHeight > 0.0F)
		{
			constraints.Add(styles::MaxHeight(styles::px(maxHeight)));
		}

		float progress = std::clamp(state.Progress, 0.0F, 1.0F);

		if (progress < 0.999F)
		{
			constraints.Add(styles::Opacity(progress));
			constraints.Add(styles::Scale(0.95F + (0.05F * progress)));
			constraints.Add(
				styles::TransformOrigin(
					transformOriginForSide(state.Result.Side)
				)
			);
		}

		return constraints;
	}

	auto Popup::RenderRootContent(State& state) -> Element
	{
		if (!state.Content)
		{
			return mocca::box(mocca::BoxDescriptor{});
		}

		styles::StyleList constraints = ContentStyle(state);

		if (constraints.Empty())
		{
			return state.Content();
		}

		return mocca::box(
			mocca::BoxDescriptor{
				.Style = std::move(constraints),
				.Children = {state.Content()},
			}
		);
	}

	auto Popup::FlagsFor(const State& state) -> std::uint64_t
	{
		std::uint64_t flags = SurfaceFlags::AutomaticSize;

		if (state.Modal)
		{
			flags |= SurfaceFlags::Modal;
		}

		if (state.DismissOnEscape)
		{
			flags |= SurfaceFlags::DismissOnEscape;
		}

		if (state.DismissOnOutsidePress)
		{
			flags |= SurfaceFlags::DismissOnOutsidePress;
		}

		if (state.DismissOnScroll)
		{
			flags |= SurfaceFlags::DismissOnScroll;
		}

		constexpr std::uint64_t DismissMask =
			SurfaceFlags::DismissOnEscape |
			SurfaceFlags::DismissOnOutsidePress | SurfaceFlags::DismissOnScroll;

		if ((flags & DismissMask) != 0)
		{
			flags |= SurfaceFlags::Dismissible;
		}

		return flags;
	}

	auto Popup::HandleCloseRequest(
		State& state,
		Surface& closing,
		SurfaceCloseReason reason
	) -> bool
	{
		if (state.SurfaceRef == nullptr)
		{
			return true;
		}

		if (state.Open.has_value() && state.Open->Value())
		{
			ChangeDetails details{.Reason = reasonToChange(reason)};
			state.Open->Set(false, details);

			if (details.Canceled)
			{
				return false;
			}
		}

		if (state.ExitDuration > 0.0F)
		{
			closing.SetZombieTimeout(Surface::ZombieHold);
		}

		return true;
	}

	void Popup::CreateSurface(const std::shared_ptr<State>& state)
	{
		SurfaceDesc desc{
			.Width = 0.0F,
			.Height = 0.0F,
			.Title = "popup",
			.Layer = state->Layer,
			.Root = [state]() -> Element
			{
				TrackRoot(*state);
				return RenderRootContent(*state);
			},
		};

		desc.Flags = FlagsFor(*state);

		auto* surface = useContext()->CreateSurface(desc);
		if (surface == nullptr)
		{
			return;
		}

		state->SurfaceRef = surface;

		surface->OnClose(
			[state](Surface& closing, SurfaceCloseReason reason) -> bool
			{ return HandleCloseRequest(*state, closing, reason); }
		);
	}

	void Popup::FocusContent(State& state)
	{
		auto* surface = state.SurfaceRef;
		if (surface == nullptr || !state.AutoFocus ||
			surface->GetState() != SurfaceState::Alive)
		{
			return;
		}

		auto* owner = surface->GetParent();
		auto routeFocus = [surface, owner](mocca::detail::NodeId id) -> void
		{
			if (id == 0)
			{
				return;
			}

			if (owner != nullptr)
			{
				owner->FocusNodeAnywhere(id, FocusReason::Keyboard);
			}
			else
			{
				surface->FocusNode(id, FocusReason::Keyboard);
			}
		};

		if (state.InitialFocus != nullptr && state.InitialFocus->Valid())
		{
			routeFocus(state.InitialFocus->Id());
		}
		else
		{
			surface->FocusNext(false);
			routeFocus(surface->GetFocusedNode());
		}
	}

	void Popup::Open()
	{
		if (_state == nullptr || !_state->Open.has_value())
		{
			return;
		}

		ChangeDetails details{.Reason = ChangeReason::Trigger};
		_state->Open->Set(true, details);
	}

	void Popup::Close(ChangeReason reason)
	{
		if (_state == nullptr || !_state->Open.has_value())
		{
			return;
		}

		ChangeDetails details{.Reason = reason};
		_state->Open->Set(false, details);
	}

	void Popup::Toggle()
	{
		if (IsOpen())
		{
			Close(ChangeReason::Trigger);
		}
		else
		{
			Open();
		}
	}

	void Popup::Reposition()
	{
		if (_state != nullptr && _state->SurfaceRef != nullptr)
		{
			Apply(_state->SurfaceRef, *_state);
		}
	}

	auto usePopup(PopupOptions options) -> Popup
	{
		auto slotRef = mocca::useRef<std::shared_ptr<Popup::State>>();
		if (slotRef.Current == nullptr)
		{
			slotRef.Current = std::make_shared<Popup::State>();
		}

		auto state = slotRef.Current;
		state->Trigger = options.Trigger;
		state->Content = options.Content;
		state->Modal = options.Modal;
		state->DismissOnEscape = options.DismissOnEscape;
		state->DismissOnOutsidePress = options.DismissOnOutsidePress;
		state->DismissOnScroll = options.DismissOnScroll;
		state->Layer = options.Layer;
		state->InitialFocus = options.InitialFocus;
		state->AutoFocus = options.AutoFocus;
		state->EnterDuration = options.EnterDuration;
		state->ExitDuration = options.ExitDuration;
		state->Curve = options.Curve;

		state->Placement = PopupPlacementOptions{
			.Preferred = options.Placement,
			.Offset = options.Offset,
			.Padding = options.Padding,
			.Flip = options.Flip,
			.Shift = options.Shift,
			.MaxWidth = options.MaxWidth,
			.MaxHeight = options.MaxHeight,
		};

		state->Open = useControllableState<bool>({
			.Value = options.Open,
			.DefaultValue = options.DefaultOpen,
			.OnChange = std::move(options.OnOpenChange),
		});

		auto popup = Popup{state};
		bool open = state->Open->Value();

		auto presence = useSurfacePresence({
			.Present = open,
			.EnterDuration = state->EnterDuration,
			.ExitDuration = state->ExitDuration,
			.Curve = state->Curve,
		});

		state->Progress = presence.Progress();
		bool present = presence.IsPresent();

		mocca::useEffect(
			[state, present]() -> mocca::CleanupFn
			{
				Surface* created = nullptr;
				if (present && state->SurfaceRef == nullptr)
				{
					Popup::CreateSurface(state);
					created = state->SurfaceRef;
				}

				return [state, created]() -> void
				{
					if (created == nullptr || state->SurfaceRef != created)
					{
						return;
					}

					state->SurfaceRef = nullptr;

					if (created->GetState() == SurfaceState::Zombie)
					{
						created->ReleaseClose();
					}
					else if (created->GetState() == SurfaceState::Alive)
					{
						created->RequestClose();
					}
				};
			},
			mocca::deps(present)
		);

		mocca::useEffect(
			[state, open]() -> void
			{
				if (open)
				{
					if (state->SurfaceRef != nullptr &&
						state->SurfaceRef->GetState() == SurfaceState::Zombie)
					{
						state->SurfaceRef->Revive();
						Popup::FocusContent(*state);
					}

					if (state->SurfaceRef != nullptr)
					{
						state->SurfaceRef->MarkDirty();
					}

					return;
				}

				if (state->SurfaceRef != nullptr && state->ExitDuration > 0.0F)
				{
					state->SurfaceRef->SetZombieTimeout(Surface::ZombieHold);
					state->SurfaceRef->RequestClose();
				}
			},
			mocca::deps(open)
		);

		mocca::useLayoutEffect(
			[state]() -> void
			{
				if (state->SurfaceRef == nullptr)
				{
					return;
				}

				state->SurfaceRef->MarkRootComponentDirty();
				state->SurfaceRef->RequestRepaint();
			}
		);

		return popup;
	}
}
