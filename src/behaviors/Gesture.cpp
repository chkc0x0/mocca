#include "behaviors/Gesture.h"
#include "anim/MotionHooks.h"
#include "anim/Spring.h"
#include "core/Application.h"
#include "core/Context.h"
#include "core/Node.h"
#include "core/Surface.h"
#include "style/StyleBuilder.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <memory>
#include <numbers>
#include <ranges>

namespace mocca::behaviors
{
	constexpr double VelocityWindowSeconds = 0.1;

	auto nextGestureOwner() -> std::uint64_t
	{
		static std::atomic<std::uint64_t> counter{0};
		return counter.fetch_add(1, std::memory_order_relaxed) + 1;
	}

	auto currentSeconds() -> double
	{
		auto* ctx = useContext();
		return ctx != nullptr ? ctx->TimeMs() / 1000.0 : 0.0;
	}

	auto resolveNode(NodeRef* ref) -> mocca::detail::Node*
	{
		if (ref == nullptr || !ref->Valid() || Application::main == nullptr)
		{
			return nullptr;
		}
		return useContext()->FindNodeById(ref->Id());
	}

	auto axisLock(DragAxis axis, Vector2 v) -> Vector2
	{
		switch (axis)
		{
		case DragAxis::Horizontal:
			v.Y = 0.0F;
			break;
		case DragAxis::Vertical:
			v.X = 0.0F;
			break;
		case DragAxis::Both:
			break;
		}
		return v;
	}

	void PointerTracker::SetSlop(float slop)
	{
		_slop = std::max(slop, 0.0F);
	}

	void PointerTracker::Begin(const PointerEvent& ev, double time)
	{
		_active = true;
		_dragging = false;
		_pointerId = ev.PointerId;
		_start = {.X = ev.X, .Y = ev.Y};
		_current = _start;
		_startTime = time;
		_samples.clear();
		_addSample(_start, time);
	}

	void PointerTracker::Move(const PointerEvent& ev, double time)
	{
		if (!_active || ev.PointerId != _pointerId)
		{
			return;
		}
		_current = {.X = ev.X, .Y = ev.Y};
		_addSample(_current, time);
		if (!_dragging)
		{
			float distance = _start.Distance(_current);
			if (_slop <= 0.0F || distance >= _slop)
			{
				_dragging = true;
			}
		}
	}

	auto PointerTracker::End(const PointerEvent& ev, double time) -> Vector2
	{
		if (!_active || ev.PointerId != _pointerId)
		{
			return {};
		}
		_current = {.X = ev.X, .Y = ev.Y};
		_addSample(_current, time);
		Vector2 velocity = _computeVelocity();
		_active = false;
		_dragging = false;
		return velocity;
	}

	void PointerTracker::Cancel()
	{
		_active = false;
		_dragging = false;
		_samples.clear();
	}

	auto PointerTracker::Active() const -> bool
	{
		return _active;
	}

	auto PointerTracker::Dragging() const -> bool
	{
		return _dragging;
	}

	auto PointerTracker::PointerId() const -> std::uint32_t
	{
		return _pointerId;
	}

	auto PointerTracker::Start() const -> Vector2
	{
		return _start;
	}

	auto PointerTracker::Current() const -> Vector2
	{
		return _current;
	}

	auto PointerTracker::Delta() const -> Vector2
	{
		return {
			.X = _current.X - _start.X,
			.Y = _current.Y - _start.Y,
		};
	}

	auto PointerTracker::Velocity() const -> Vector2
	{
		return _computeVelocity();
	}

	auto PointerTracker::Elapsed(double now) const -> double
	{
		return now - _startTime;
	}

	void PointerTracker::_addSample(Vector2 position, double time)
	{
		_samples.push_back({.Position = position, .Time = time});
		if (_samples.size() > 64)
		{
			auto cutoff = _samples.end() - 32;
			_samples.erase(_samples.begin(), cutoff);
		}
	}

	auto PointerTracker::_computeVelocity() const -> Vector2
	{
		if (_samples.empty())
		{
			return {};
		}
		const auto& latest = _samples.back();
		const auto* oldest = &_samples.front();
		for (const auto& _sample : std::views::reverse(_samples))
		{
			if (latest.Time - _sample.Time > VelocityWindowSeconds)
			{
				break;
			}
			oldest = &_sample;
		}

		double dt = latest.Time - oldest->Time;
		if (dt <= 1e-5)
		{
			return {};
		}
		return {
			.X = static_cast<float>(
				(latest.Position.X - oldest->Position.X) / dt
			),
			.Y = static_cast<float>(
				(latest.Position.Y - oldest->Position.Y) / dt
			),
		};
	}

	struct PanHookState
	{
	public:
		mocca::detail::HookStore* Store = nullptr;
		mocca::detail::NodeId Id = 0;
		std::uint32_t AnimHook = 0;
		PanOptions Options;
		PointerTracker Tracker;
		bool Active = false;
		bool Dragging = false;
		bool Captured = false;
		DragAxis EffectiveAxis = DragAxis::Both;
		Vector2 BaseOffset{};
		Vector2 Offset{};
		Vector2 Velocity{};
		std::uint64_t Owner = 0;
		std::uint64_t AnimEpoch = 0;
		bool AnimRunning = false;
		std::shared_ptr<anim::ValueState<Vector2>> OffsetState;
		std::shared_ptr<anim::ValueState<Vector2>> VelocityState;
		std::shared_ptr<anim::ValueState<bool>> DraggingState;
	};

	template <typename T>
	auto setMotionValue(
		const std::shared_ptr<anim::ValueState<T>>& state,
		const T& value
	) -> void
	{
		if (!state || anim::valueEquals(state->Value, value))
		{
			return;
		}
		state->Value = value;
		anim::notifyValue(*state, state->Value);
	}

	auto applyPanTranslate(PanHookState& state) -> void
	{
		if (!state.Options.ApplyTranslate)
		{
			return;
		}
		auto* node = resolveNode(state.Options.Ref);
		if (node == nullptr)
		{
			return;
		}
		node->RuntimeStyle.Remove(styles::StyleProperty::Translate);
		node->RuntimeStyle.Add(
			styles::Translate(state.Offset.X, state.Offset.Y)
		);
		node->StyleDirty = true;
		node->MarkStyleUp();
		if (node->Surface != nullptr)
		{
			node->Surface->MarkAnimating();
			node->Surface->RequestRepaint();
		}
	}

	auto applyDraggingState(PanHookState& state, bool dragging) -> void
	{
		if (!state.Options.SetDraggingState)
		{
			return;
		}
		auto* node = resolveNode(state.Options.Ref);
		if (node == nullptr)
		{
			return;
		}
		node->SetState("dragging", dragging);
		if (node->Surface != nullptr)
		{
			node->Surface->RequestRepaint();
		}
	}

	auto claimGesture(PanHookState& state, std::uint32_t pointerId) -> bool
	{
		if (state.Options.Ref == nullptr)
		{
			return true;
		}
		Surface* surface = state.Options.Ref->Surface();
		if (surface == nullptr)
		{
			return true;
		}
		return surface->ClaimGesture(pointerId, state.Owner);
	}

	auto releaseGesture(PanHookState& state, std::uint32_t pointerId) -> void
	{
		if (state.Options.Ref == nullptr)
		{
			return;
		}
		if (Surface* surface = state.Options.Ref->Surface())
		{
			surface->ReleaseGesture(pointerId, state.Owner);
		}
	}

	auto capturePointer(PanHookState& state, std::uint32_t pointerId) -> bool
	{
		state.Captured = false;
		if (state.Options.Ref == nullptr)
		{
			return true;
		}
		auto* node = resolveNode(state.Options.Ref);
		if (node == nullptr || node->Surface == nullptr)
		{
			return false;
		}
		if (!node->Surface->TryCapturePointer(node->Id, pointerId))
		{
			return false;
		}
		state.Captured = true;
		return true;
	}

	auto releaseCapture(PanHookState& state, std::uint32_t pointerId) -> void
	{
		if (!state.Captured)
		{
			return;
		}
		auto* node = resolveNode(state.Options.Ref);
		if (node != nullptr && node->Surface != nullptr &&
			node->Surface->GetCapturedNode(pointerId) == node->Id)
		{
			node->Surface->ReleasePointer(pointerId);
		}
		state.Captured = false;
	}

	auto clampAxis(float value, float minValue, float maxValue, float elastic)
		-> float
	{
		if (minValue > maxValue)
		{
			std::swap(minValue, maxValue);
		}
		if (value < minValue)
		{
			return elastic > 0.0F ? minValue + ((value - minValue) * elastic)
								  : minValue;
		}
		if (value > maxValue)
		{
			return elastic > 0.0F ? maxValue + ((value - maxValue) * elastic)
								  : maxValue;
		}
		return value;
	}

	auto clampToBounds(const PanOptions& options, Vector2 value) -> Vector2
	{
		return {
			.X = clampAxis(value.X, options.Min.X, options.Max.X, 0.0F),
			.Y = clampAxis(value.Y, options.Min.Y, options.Max.Y, 0.0F),
		};
	}

	auto constrainToOptions(const PanOptions& options, Vector2 value) -> Vector2
	{
		return {
			.X = clampAxis(
				value.X,
				options.Min.X,
				options.Max.X,
				options.Elastic
			),
			.Y = clampAxis(
				value.Y,
				options.Min.Y,
				options.Max.Y,
				options.Elastic
			),
		};
	}

	auto reducedMotionActive() -> bool
	{
		return Application::main != nullptr &&
			   Application::main->ReducedMotion();
	}

	auto startSpring(
		const std::shared_ptr<PanHookState>& statePtr,
		Vector2 target,
		Vector2 velocity
	) -> void
	{
		PanHookState& state = *statePtr;
		if (reducedMotionActive())
		{
			state.Offset = target;
			state.Velocity = {};
			setMotionValue(state.OffsetState, target);
			setMotionValue(state.VelocityState, state.Velocity);
			applyPanTranslate(state);
			state.AnimRunning = false;
			return;
		}
		std::uint64_t epoch = ++state.AnimEpoch;
		state.AnimRunning = true;

		if (state.Offset == target && velocity.Length() < 1.0F)
		{
			setMotionValue(state.OffsetState, target);
			state.Offset = target;
			state.Velocity = {};
			setMotionValue(state.VelocityState, state.Velocity);
			applyPanTranslate(state);
			state.AnimRunning = false;
			return;
		}

		auto curve = anim::spring(300.0F, 30.0F, 1.0F);
		anim::SpringState springX;
		springX.Reset(velocity.X);
		springX.RestDelta = 0.05F;
		springX.RestSpeed = 1.0F;
		anim::SpringState springY;
		springY.Reset(velocity.Y);
		springY.RestDelta = 0.05F;
		springY.RestSpeed = 1.0F;

		std::weak_ptr<PanHookState> weak = statePtr;
		state.Store->PushAnimation(
			state.Id,
			state.AnimHook,
			[weak, epoch, target, springX, springY, curve](double dt) mutable
				-> bool
			{
				auto state = weak.lock();
				if (!state || state->AnimEpoch != epoch)
				{
					return false;
				}
				Vector2 offset = state->Offset;
				if (dt > 0.0)
				{
					auto step = static_cast<float>(dt);
					offset.X = anim::springStep(
						offset.X,
						target.X,
						springX,
						curve,
						step
					);
					offset.Y = anim::springStep(
						offset.Y,
						target.Y,
						springY,
						curve,
						step
					);
				}
				Vector2 previous = state->Offset;
				state->Offset = offset;
				state->Velocity = {
					.X = springX.Velocity,
					.Y = springY.Velocity,
				};
				setMotionValue(state->OffsetState, offset);
				setMotionValue(state->VelocityState, state->Velocity);
				applyPanTranslate(*state);

				if (state->Options.OnOffset)
				{
					state->Options.OnOffset(
						offset,
						Vector2{
							.X = offset.X - previous.X,
							.Y = offset.Y - previous.Y,
						}
					);
				}

				bool settled =
					anim::springSettled(offset.X, target.X, springX) &&
					anim::springSettled(offset.Y, target.Y, springY);
				if (settled)
				{
					state->Offset = target;
					state->Velocity = {};
					setMotionValue(state->OffsetState, target);
					setMotionValue(state->VelocityState, state->Velocity);
					applyPanTranslate(*state);
					state->AnimRunning = false;
					return false;
				}
				return true;
			}
		);
	}

	auto startCoast(
		const std::shared_ptr<PanHookState>& statePtr,
		Vector2 velocity
	) -> void
	{
		PanHookState& state = *statePtr;
		if (reducedMotionActive())
		{
			return;
		}
		float speed = velocity.Length();
		if (!state.Options.Momentum || speed < state.Options.MinFlingSpeed)
		{
			return;
		}

		std::uint64_t epoch = ++state.AnimEpoch;
		PanOptions options = state.Options;
		float friction = std::max(options.Friction, 0.01F);
		Vector2 offset = state.Offset;
		Vector2 velocityState = velocity;
		state.AnimRunning = true;

		std::weak_ptr<PanHookState> weak = statePtr;
		state.Store->PushAnimation(
			state.Id,
			state.AnimHook,
			[weak, epoch, options, friction, offset, velocityState](
				double dt
			) mutable -> bool
			{
				auto state = weak.lock();
				if (!state || state->AnimEpoch != epoch)
				{
					return false;
				}

				float step = std::max(0.0F, static_cast<float>(dt));
				float decay = std::exp(-friction * step);
				float factor = friction > 0.0F ? (1.0F - decay) / friction
											   : step;
				offset.X += velocityState.X * factor;
				offset.Y += velocityState.Y * factor;
				velocityState.X *= decay;
				velocityState.Y *= decay;

				if (offset.X < options.Min.X)
				{
					offset.X = options.Min.X;
					velocityState.X = std::max(velocityState.X, 0.0F);
				}
				if (offset.X > options.Max.X)
				{
					offset.X = options.Max.X;
					velocityState.X = std::min(velocityState.X, 0.0F);
				}
				if (offset.Y < options.Min.Y)
				{
					offset.Y = options.Min.Y;
					velocityState.Y = std::max(velocityState.Y, 0.0F);
				}
				if (offset.Y > options.Max.Y)
				{
					offset.Y = options.Max.Y;
					velocityState.Y = std::min(velocityState.Y, 0.0F);
				}

				bool done = velocityState.Length() < 5.0F;
				if (done)
				{
					velocityState = {};
				}

				Vector2 previous = state->Offset;
				state->Offset = offset;
				state->Velocity = velocityState;
				setMotionValue(state->OffsetState, offset);
				setMotionValue(state->VelocityState, velocityState);
				applyPanTranslate(*state);

				if (state->Options.OnOffset)
				{
					state->Options.OnOffset(
						offset,
						Vector2{
							.X = offset.X - previous.X,
							.Y = offset.Y - previous.Y,
						}
					);
				}

				if (done)
				{
					state->AnimRunning = false;
					return false;
				}
				return true;
			}
		);
	}

	auto finishPan(
		const std::shared_ptr<PanHookState>& statePtr,
		const PointerEvent& ev,
		bool canceled
	) -> void
	{
		PanHookState& state = *statePtr;
		if (!state.Active || ev.PointerId != state.Tracker.PointerId())
		{
			return;
		}

		double now = currentSeconds();
		Vector2 velocity = canceled ? Vector2{} : state.Tracker.End(ev, now);
		if (canceled)
		{
			state.Tracker.Cancel();
		}

		state.Active = false;
		bool wasDragging = state.Dragging;
		state.Dragging = false;
		releaseCapture(state, ev.PointerId);
		releaseGesture(state, ev.PointerId);

		if (!wasDragging)
		{
			return;
		}

		velocity = axisLock(state.EffectiveAxis, velocity);
		setMotionValue(state.DraggingState, false);
		applyDraggingState(state, false);
		state.Velocity = velocity;
		setMotionValue(state.VelocityState, velocity);
		if (state.Options.OnEnd)
		{
			state.Options.OnEnd(state.Offset, velocity);
		}

		if (canceled)
		{
			if (state.Options.SpringBackOnCancel)
			{
				startSpring(
					statePtr,
					clampToBounds(state.Options, state.BaseOffset),
					{}
				);
			}
			return;
		}

		Vector2 clamped = clampToBounds(state.Options, state.Offset);
		if (clamped != state.Offset)
		{
			startSpring(statePtr, clamped, velocity);
			return;
		}
		startCoast(statePtr, velocity);
	}

	template <typename State>
	void detachMotionState(const std::shared_ptr<State>& valueState)
	{
		if (!valueState)
		{
			return;
		}

		valueState->Subscribers.clear();
		valueState->Dirty = nullptr;
		valueState->IsRenderingThis = nullptr;
		valueState->PushAnimation = nullptr;
	}

	auto createPanState(
		mocca::detail::HookStore* store,
		mocca::detail::NodeId id,
		std::uint32_t hook
	) -> std::shared_ptr<PanHookState>
	{
		auto state = std::make_shared<PanHookState>();
		state->OffsetState = std::make_shared<anim::ValueState<Vector2>>();
		state->VelocityState = std::make_shared<anim::ValueState<Vector2>>();
		state->DraggingState = std::make_shared<anim::ValueState<bool>>();
		state->Owner = nextGestureOwner();
		mocca::detail::setupValueState(store, id, hook, state->OffsetState);
		mocca::detail::setupValueState(store, id, hook, state->VelocityState);
		mocca::detail::setupValueState(store, id, hook, state->DraggingState);
		return state;
	}

	void detachPanState(const std::shared_ptr<PanHookState>& state)
	{
		state->AnimEpoch++;

		if (state->Active)
		{
			releaseCapture(*state, state->Tracker.PointerId());
			releaseGesture(*state, state->Tracker.PointerId());
		}

		state->Active = false;
		state->Dragging = false;

		detachMotionState(state->OffsetState);
		detachMotionState(state->VelocityState);
		detachMotionState(state->DraggingState);
	}

	void cancelPan(const std::shared_ptr<PanHookState>& statePtr)
	{
		PanHookState& state = *statePtr;

		if (state.Active)
		{
			PointerEvent synth{};
			synth.EventType = PointerEvent::Type::Cancel;
			synth.PointerId = state.Tracker.PointerId();
			synth.X = state.Tracker.Current().X;
			synth.Y = state.Tracker.Current().Y;
			finishPan(statePtr, synth, true);
			return;
		}

		state.AnimEpoch++;
		state.AnimRunning = false;
		startSpring(
			statePtr,
			clampToBounds(state.Options, state.BaseOffset),
			{}
		);
	}

	void panPointerDown(PanHookState& s, PointerEvent& ev)
	{
		if (ev.Button != 0 || !ev.IsPrimary || s.Active)
		{
			return;
		}

		if (s.Options.Ref != nullptr && !s.Options.Ref->Valid())
		{
			return;
		}

		if (s.Options.TouchOnly && ev.Device != PointerDevice::Touch)
		{
			return;
		}

		s.AnimEpoch++;
		s.AnimRunning = false;
		s.Tracker.SetSlop(s.Options.Threshold);
		s.Tracker.Begin(ev, currentSeconds());
		s.Active = true;
		s.Dragging = false;
		s.Captured = false;
		s.EffectiveAxis = s.Options.Axis;
		s.BaseOffset = s.Offset;

		if (s.Options.CaptureOnDown && !capturePointer(s, ev.PointerId))
		{
			s.Tracker.Cancel();
			s.Active = false;
			return;
		}

		if (s.Options.StopOnDown)
		{
			ev.PreventDefault = true;
			ev.StopPropagation = true;
		}
	}

	auto beginPanDrag(PanHookState& s, const PointerEvent& ev) -> bool
	{
		if (s.Options.LockAxis && s.Options.Axis == DragAxis::Both)
		{
			Vector2 lockDelta = s.Tracker.Delta();
			s.EffectiveAxis = std::abs(lockDelta.X) >= std::abs(lockDelta.Y)
								  ? DragAxis::Horizontal
								  : DragAxis::Vertical;
		}
		else
		{
			s.EffectiveAxis = s.Options.Axis;
		}

		if (!s.Options.CaptureOnDown && !s.Captured &&
			!capturePointer(s, ev.PointerId))
		{
			s.Tracker.Cancel();
			s.Active = false;
			return false;
		}

		if (!claimGesture(s, ev.PointerId))
		{
			releaseCapture(s, ev.PointerId);
			s.Tracker.Cancel();
			s.Active = false;
			return false;
		}

		s.Dragging = true;
		setMotionValue(s.DraggingState, true);
		applyDraggingState(s, true);

		if (s.Options.OnStart)
		{
			s.Options.OnStart();
		}

		return true;
	}

	void applyPanMove(PanHookState& s, PointerEvent& ev)
	{
		Vector2 delta = axisLock(s.EffectiveAxis, s.Tracker.Delta());
		Vector2 raw{
			.X = s.BaseOffset.X + delta.X,
			.Y = s.BaseOffset.Y + delta.Y,
		};
		Vector2 applied = constrainToOptions(s.Options, raw);
		Vector2 appliedDelta{
			.X = applied.X - s.Offset.X,
			.Y = applied.Y - s.Offset.Y,
		};
		Vector2 velocity = axisLock(s.EffectiveAxis, s.Tracker.Velocity());

		s.Offset = applied;
		s.Velocity = velocity;
		setMotionValue(s.OffsetState, applied);
		setMotionValue(s.VelocityState, velocity);
		applyPanTranslate(s);

		if (s.Options.OnMove)
		{
			s.Options.OnMove(applied, appliedDelta);
		}

		if (s.Options.OnOffset)
		{
			s.Options.OnOffset(applied, appliedDelta);
		}

		ev.PreventDefault = true;
		ev.StopPropagation = true;
	}

	void panPointerMove(PanHookState& s, PointerEvent& ev)
	{
		if (!s.Active || ev.PointerId != s.Tracker.PointerId())
		{
			return;
		}

		s.Tracker.Move(ev, currentSeconds());

		if (!s.Tracker.Dragging())
		{
			return;
		}

		if (!s.Dragging && !beginPanDrag(s, ev))
		{
			return;
		}

		applyPanMove(s, ev);
	}

	void panPointerUp(
		const std::shared_ptr<PanHookState>& statePtr,
		PointerEvent& ev
	)
	{
		PanHookState& s = *statePtr;

		if (!s.Active || ev.PointerId != s.Tracker.PointerId())
		{
			return;
		}

		bool wasDragging = s.Dragging;
		finishPan(statePtr, ev, false);

		if (wasDragging)
		{
			ev.StopPropagation = true;
		}
	}

	void panPointerCancel(
		const std::shared_ptr<PanHookState>& statePtr,
		PointerEvent& ev
	)
	{
		PanHookState& s = *statePtr;

		if (!s.Active || ev.PointerId != s.Tracker.PointerId())
		{
			return;
		}

		finishPan(statePtr, ev, true);
	}

	auto usePanImpl(const PanOptions& options, bool forceApply) -> PanResult
	{
		auto& f = mocca::detail::currentFrame();
		std::uint32_t hook = f.NextHook++;
		std::uint32_t animHook = f.NextHook++;
		mocca::detail::HookStore* store = f.Store;
		mocca::detail::NodeId id = f.Component;

		PanOptions opts = options;
		if (forceApply)
		{
			opts.ApplyTranslate = true;
			opts.SetDraggingState = true;
		}

		auto& slot = store->GetOrCreate<std::shared_ptr<PanHookState>>(
			id,
			hook,
			std::shared_ptr<PanHookState>{}
		);

		if (!slot)
		{
			slot = createPanState(store, id, hook);

			auto state = slot;
			store->PushUnmount(
				id,
				[state]() -> void { detachPanState(state); }
			);
		}

		slot->Store = store;
		slot->Id = id;
		slot->AnimHook = animHook;
		slot->Options = std::move(opts);

		auto state = slot;

		auto downHandler = on(
			events::PointerDown,
			[state](PointerEvent& ev) -> void { panPointerDown(*state, ev); }
		);

		auto moveHandler = on(
			events::PointerMove,
			[state](PointerEvent& ev) -> void { panPointerMove(*state, ev); }
		);

		auto upHandler = on(
			events::PointerUp,
			[state](PointerEvent& ev) -> void { panPointerUp(state, ev); }
		);

		auto cancelHandler = on(
			events::PointerCancel,
			[state](PointerEvent& ev) -> void { panPointerCancel(state, ev); }
		);

		return PanResult{
			.Offset = anim::MotionValue<Vector2>{slot->OffsetState},
			.Velocity = anim::MotionValue<Vector2>{slot->VelocityState},
			.Dragging = anim::MotionValue<bool>{slot->DraggingState},
			.Events =
				EventView{
					std::move(downHandler),
					std::move(moveHandler),
					std::move(upHandler),
					std::move(cancelHandler),
				},
			.Cancel = [state]() -> void { cancelPan(state); },
		};
	}

	auto usePan(const PanOptions& options) -> PanResult
	{
		return usePanImpl(options, false);
	}

	auto useDrag(const DragOptions& options) -> DragResult
	{
		return usePanImpl(options, true);
	}

	auto usePinchImpl(
		const PinchOptions& options,
		bool trackScale,
		bool trackRotation
	) -> PinchResult;

	auto usePinch(const PinchOptions& options) -> PinchResult
	{
		return usePinchImpl(options, true, false);
	}

	auto useRotate(const RotateOptions& options) -> PinchResult
	{
		return usePinchImpl(options, false, true);
	}

	auto usePinchRotate(const PinchOptions& options) -> PinchResult
	{
		return usePinchImpl(options, true, true);
	}

	struct PinchHookState
	{
	public:
		struct PointerPoint
		{
			std::uint32_t PointerId = 0;
			Vector2 Position{};
		};

		mocca::detail::HookStore* Store = nullptr;
		mocca::detail::NodeId Id = 0;
		mocca::detail::NodeId Hook = 0;
		NodeRef* Ref = nullptr;
		PinchOptions Options;
		bool TrackScale = false;
		bool TrackRotation = false;
		bool Active = false;
		bool Dead = false;
		bool Rejected = false;
		bool GeometryReady = false;
		bool TrackpadActive = false;
		std::uint64_t Owner = 0;
		std::vector<PointerPoint> Pointers;
		Vector2 StartMid{};
		Vector2 CurrentOrigin{};
		float StartDistance = 1.0F;
		double LastAngle = 0.0;
		double AccumRotation = 0.0;
		double CurrentScale = 1.0;
		double CurrentRotation = 0.0;
		double TrackpadScale = 1.0;
		bool TransformBaseCaptured = false;
		Vector2 BaseScale{.X = 1.0F, .Y = 1.0F};
		float BaseRotate = 0.0F;
		std::shared_ptr<anim::ValueState<double>> ScaleState;
		std::shared_ptr<anim::ValueState<double>> RotationState;
		std::shared_ptr<anim::ValueState<Vector2>> OriginState;
		std::shared_ptr<anim::ValueState<bool>> ActiveState;
	};

	constexpr double Pi = std::numbers::pi;

	auto clampPinchScale(const PinchOptions& options, double scale) -> double
	{
		if (options.MinScale > 0.0F)
		{
			scale = std::max(scale, static_cast<double>(options.MinScale));
		}
		if (options.MaxScale > 0.0F)
		{
			scale = std::min(scale, static_cast<double>(options.MaxScale));
		}
		return scale;
	}

	auto clampPinchRotation(const PinchOptions& options, double rotation)
		-> double
	{
		if (options.MinRotation > -1.0e29F)
		{
			rotation =
				std::max(rotation, static_cast<double>(options.MinRotation));
		}
		if (options.MaxRotation < 1.0e29F)
		{
			rotation =
				std::min(rotation, static_cast<double>(options.MaxRotation));
		}
		return rotation;
	}

	auto applyPinchTransform(PinchHookState& state) -> void
	{
		if (!state.Options.ApplyTransform)
		{
			return;
		}
		auto* node = resolveNode(state.Options.Ref);
		if (node == nullptr)
		{
			return;
		}

		if (!state.TransformBaseCaptured)
		{
			const auto& style = node->ResolveStyle();
			state.BaseScale = style.Transform.Scale;
			state.BaseRotate = style.Transform.Rotate;
			state.TransformBaseCaptured = true;
		}

		float scale = state.TrackScale ? static_cast<float>(state.CurrentScale)
									   : 1.0F;
		float rotation = state.TrackRotation
							 ? static_cast<float>(state.CurrentRotation)
							 : 0.0F;

		node->RuntimeStyle.Remove(styles::StyleProperty::Scale);
		node->RuntimeStyle.Remove(styles::StyleProperty::Rotate);
		if (state.TrackScale)
		{
			node->RuntimeStyle.Add(
				styles::Scale(
					state.BaseScale.X * scale,
					state.BaseScale.Y * scale
				)
			);
			if (state.Options.Ref != nullptr && state.Options.Ref->Valid())
			{
				Rectangle rect = state.Options.Ref->Rect();
				node->RuntimeStyle.Remove(
					styles::StyleProperty::TransformOrigin
				);
				node->RuntimeStyle.Add(
					styles::TransformOrigin(
						styles::Vector2Length{
							.X = styles::px(state.CurrentOrigin.X - rect.X),
							.Y = styles::px(state.CurrentOrigin.Y - rect.Y),
						}
					)
				);
			}
		}
		if (state.TrackRotation)
		{
			node->RuntimeStyle.Add(styles::Rotate(state.BaseRotate + rotation));
		}

		node->StyleDirty = true;
		node->MarkStyleUp();
		if (node->Surface != nullptr)
		{
			node->Surface->MarkAnimating();
			node->Surface->RequestRepaint();
		}
	}

	auto applyPinchingState(PinchHookState& state, bool on) -> void
	{
		if (!state.Options.SetPinchingState)
		{
			return;
		}
		auto* node = resolveNode(state.Options.Ref);
		if (node == nullptr)
		{
			return;
		}
		node->SetState("pinching", on);
		if (node->Surface != nullptr)
		{
			node->Surface->RequestRepaint();
		}
	}

	auto claimPinch(PinchHookState& state) -> bool
	{
		if (state.Options.Ref == nullptr)
		{
			return true;
		}
		Surface* surface = state.Options.Ref->Surface();
		if (surface == nullptr)
		{
			return true;
		}

		for (const auto& pointer : state.Pointers)
		{
			if (!surface->ClaimGesture(pointer.PointerId, state.Owner))
			{
				return false;
			}
		}
		return true;
	}

	auto releasePinchCapture(PinchHookState& state, std::uint32_t pointerId)
		-> void
	{
		auto* node = resolveNode(state.Options.Ref);
		if (node == nullptr || node->Surface == nullptr)
		{
			return;
		}
		if (node->Surface->GetCapturedNode(pointerId) == node->Id)
		{
			node->Surface->ReleasePointer(pointerId);
		}
		if (node->Surface->GestureOwner(pointerId) == state.Owner)
		{
			node->Surface->ReleaseGesture(pointerId, state.Owner);
		}
	}

	auto setPinchValues(
		PinchHookState& state,
		double scale,
		double rotation,
		Vector2 origin
	) -> void
	{
		state.CurrentScale = state.TrackScale ? scale : 1.0;
		state.CurrentRotation = state.TrackRotation ? rotation : 0.0;
		state.CurrentOrigin = origin;

		setMotionValue(
			state.ScaleState,
			state.TrackScale ? state.CurrentScale : 1.0
		);
		setMotionValue(
			state.RotationState,
			state.TrackRotation ? state.CurrentRotation : 0.0
		);
		setMotionValue(state.OriginState, origin);
		applyPinchTransform(state);
	}

	auto finishPinch(
		const std::shared_ptr<PinchHookState>& statePtr,
		bool canceled
	) -> void
	{
		PinchHookState& state = *statePtr;
		if (!state.Active && !state.TrackpadActive)
		{
			return;
		}

		for (const auto& pointer : state.Pointers)
		{
			releasePinchCapture(state, pointer.PointerId);
		}
		state.Pointers.clear();
		state.Active = false;
		state.TrackpadActive = false;
		state.GeometryReady = false;
		state.Rejected = false;
		state.TransformBaseCaptured = false;

		setMotionValue(state.ActiveState, false);
		applyPinchingState(state, false);

		if (state.Options.OnEnd)
		{
			state.Options.OnEnd(
				state.CurrentScale,
				state.CurrentRotation,
				state.CurrentOrigin,
				canceled
			);
		}
	}

	auto beginPinch(
		const std::shared_ptr<PinchHookState>& statePtr,
		double scale,
		double rotation,
		Vector2 origin
	) -> bool
	{
		PinchHookState& state = *statePtr;
		if (!claimPinch(state))
		{
			for (const auto& pointer : state.Pointers)
			{
				releasePinchCapture(state, pointer.PointerId);
			}
			state.Pointers.clear();
			state.GeometryReady = false;
			state.Rejected = true;
			return false;
		}

		state.Active = true;
		state.TransformBaseCaptured = false;
		setMotionValue(state.ActiveState, true);
		applyPinchingState(state, true);
		setPinchValues(state, scale, rotation, origin);
		if (state.Options.OnStart)
		{
			state.Options.OnStart(scale, rotation, origin);
		}
		return true;
	}

	auto updatePinch(
		const std::shared_ptr<PinchHookState>& statePtr,
		double rawScale,
		double rawRotation,
		Vector2 origin
	) -> void
	{
		PinchHookState& state = *statePtr;
		double scale = clampPinchScale(state.Options, rawScale);
		double rotation = clampPinchRotation(state.Options, rawRotation);

		if (!state.Active)
		{
			auto threshold = static_cast<double>(state.Options.Threshold);
			bool qualifies = threshold <= 0.0
								 ? (rawScale != 1.0 || rawRotation != 0.0)
								 : (std::abs(scale - 1.0) >= threshold ||
									std::abs(rotation) >= threshold);
			if (!qualifies)
			{
				return;
			}
			if (!beginPinch(statePtr, scale, rotation, origin))
			{
				return;
			}
		}

		setPinchValues(state, scale, rotation, origin);
		if (state.Options.OnMove)
		{
			state.Options.OnMove(scale, rotation, origin);
		}
	}

	auto pinchGeometry(PinchHookState& state) -> void
	{
		if (state.Pointers.size() < 2)
		{
			state.GeometryReady = false;
			return;
		}
		Vector2 a = state.Pointers[0].Position;
		Vector2 b = state.Pointers[1].Position;
		state.StartMid = {
			.X = (a.X + b.X) * 0.5F,
			.Y = (a.Y + b.Y) * 0.5F,
		};
		state.CurrentOrigin = state.StartMid;
		state.StartDistance = std::max(a.Distance(b), 0.001F);
		state.LastAngle = std::atan2(
			static_cast<double>(b.Y - a.Y),
			static_cast<double>(b.X - a.X)
		);
		state.AccumRotation = 0.0;
		state.GeometryReady = true;
	}

	auto findPinchPointer(PinchHookState& state, std::uint32_t pointerId)
		-> PinchHookState::PointerPoint*
	{
		for (auto& pointer : state.Pointers)
		{
			if (pointer.PointerId == pointerId)
			{
				return &pointer;
			}
		}

		return nullptr;
	}

	auto createPinchState(
		mocca::detail::HookStore* store,
		mocca::detail::NodeId id,
		std::uint32_t hook
	) -> std::shared_ptr<PinchHookState>
	{
		auto state = std::make_shared<PinchHookState>();
		state->ScaleState = std::make_shared<anim::ValueState<double>>();
		state->RotationState = std::make_shared<anim::ValueState<double>>();
		state->OriginState = std::make_shared<anim::ValueState<Vector2>>();
		state->ActiveState = std::make_shared<anim::ValueState<bool>>();
		state->ScaleState->Value = 1.0;
		state->RotationState->Value = 0.0;
		state->OriginState->Value = {};
		state->ActiveState->Value = false;
		state->Owner = nextGestureOwner();
		mocca::detail::setupValueState(store, id, hook, state->ScaleState);
		mocca::detail::setupValueState(store, id, hook, state->RotationState);
		mocca::detail::setupValueState(store, id, hook, state->OriginState);
		mocca::detail::setupValueState(store, id, hook, state->ActiveState);
		return state;
	}

	void detachPinchState(const std::shared_ptr<PinchHookState>& state)
	{
		state->Dead = true;

		if (state->Active || state->TrackpadActive)
		{
			finishPinch(state, true);
		}

		for (const auto& pointer : state->Pointers)
		{
			releasePinchCapture(*state, pointer.PointerId);
		}

		state->Pointers.clear();

		detachMotionState(state->ScaleState);
		detachMotionState(state->RotationState);
		detachMotionState(state->OriginState);
		detachMotionState(state->ActiveState);
	}

	void pinchPointerDown(PinchHookState& s, PointerEvent& ev)
	{
		if (ev.Button != 0 || s.Dead)
		{
			return;
		}

		if (s.Options.Ref != nullptr && !s.Options.Ref->Valid())
		{
			return;
		}

		if (s.Pointers.size() >= 2 ||
			findPinchPointer(s, ev.PointerId) != nullptr)
		{
			return;
		}

		if (s.TrackpadActive || (s.Active && !s.GeometryReady))
		{
			return;
		}

		auto* node = resolveNode(s.Options.Ref);
		if (node != nullptr && node->Surface != nullptr)
		{
			if (!node->Surface->TryCapturePointer(node->Id, ev.PointerId))
			{
				return;
			}
		}

		s.Pointers.push_back({
			.PointerId = ev.PointerId,
			.Position = {.X = ev.X, .Y = ev.Y},
		});

		if (s.Pointers.size() == 2)
		{
			s.Rejected = false;
			pinchGeometry(s);
		}
	}

	void pinchMoveGeometry(const std::shared_ptr<PinchHookState>& statePtr)
	{
		PinchHookState& s = *statePtr;
		Vector2 a = s.Pointers[0].Position;
		Vector2 b = s.Pointers[1].Position;
		Vector2 origin{
			.X = (a.X + b.X) * 0.5F,
			.Y = (a.Y + b.Y) * 0.5F,
		};
		float distance = std::max(a.Distance(b), 0.001F);
		auto rawScale = static_cast<double>(distance / s.StartDistance);
		double angle = std::atan2(
			static_cast<double>(b.Y - a.Y),
			static_cast<double>(b.X - a.X)
		);
		double delta = angle - s.LastAngle;

		while (delta > Pi)
		{
			delta -= 2.0 * Pi;
		}

		while (delta < -Pi)
		{
			delta += 2.0 * Pi;
		}

		s.LastAngle = angle;
		s.AccumRotation += delta * (180.0 / Pi);
		updatePinch(statePtr, rawScale, s.AccumRotation, origin);
	}

	void pinchPointerMove(
		const std::shared_ptr<PinchHookState>& statePtr,
		PointerEvent& ev
	)
	{
		PinchHookState& s = *statePtr;

		auto* pointer = findPinchPointer(s, ev.PointerId);
		if (pointer == nullptr)
		{
			return;
		}

		pointer->Position = {.X = ev.X, .Y = ev.Y};

		if (s.Pointers.size() < 2 || !s.GeometryReady || s.Rejected)
		{
			return;
		}

		pinchMoveGeometry(statePtr);

		if (s.Active)
		{
			ev.StopPropagation = true;
			ev.PreventDefault = true;
		}
	}

	auto pinchPointerRelease(
		const std::shared_ptr<PinchHookState>& statePtr,
		std::uint32_t pointerId,
		bool cancelled
	) -> bool
	{
		PinchHookState& s = *statePtr;

		auto* pointer = findPinchPointer(s, pointerId);
		if (pointer == nullptr)
		{
			return false;
		}

		bool wasActive = s.Active;
		releasePinchCapture(s, pointerId);
		s.Pointers.erase(s.Pointers.begin() + (pointer - s.Pointers.data()));

		if (wasActive)
		{
			finishPinch(statePtr, cancelled);
			return !cancelled;
		}

		if (s.Pointers.size() < 2)
		{
			s.GeometryReady = false;
			s.Rejected = false;
		}

		return false;
	}

	auto beginTrackpadPinch(PinchHookState& s, PinchEvent& ev) -> void
	{
		if (s.Active && !s.TrackpadActive)
		{
			return;
		}

		s.TrackpadActive = true;
		s.TrackpadScale = 1.0;
		s.CurrentOrigin = {.X = ev.X, .Y = ev.Y};
		s.Active = true;
		s.TransformBaseCaptured = false;
		setMotionValue(s.ActiveState, true);
		applyPinchingState(s, true);
		setPinchValues(s, 1.0, 0.0, s.CurrentOrigin);

		if (s.Options.OnStart)
		{
			s.Options.OnStart(1.0, 0.0, s.CurrentOrigin);
		}
	}

	auto updateTrackpadPinch(PinchHookState& s, PinchEvent& ev) -> void
	{
		if (ev.Scale > 0.0F)
		{
			s.TrackpadScale *= static_cast<double>(ev.Scale);
		}

		double scale = clampPinchScale(s.Options, s.TrackpadScale);
		setPinchValues(s, scale, 0.0, {.X = ev.X, .Y = ev.Y});

		if (s.Options.OnMove)
		{
			s.Options
				.OnMove(s.CurrentScale, s.CurrentRotation, s.CurrentOrigin);
		}
	}

	auto endTrackpadPinch(PinchHookState& s) -> void
	{
		s.TrackpadActive = false;
		s.Active = false;
		setMotionValue(s.ActiveState, false);
		applyPinchingState(s, false);
		s.TransformBaseCaptured = false;

		if (s.Options.OnEnd)
		{
			s.Options.OnEnd(
				s.CurrentScale,
				s.CurrentRotation,
				s.CurrentOrigin,
				false
			);
		}
	}

	void trackpadPinch(PinchHookState& s, PinchEvent& ev)
	{
		if (ev.EventType == PinchEvent::Type::Begin)
		{
			beginTrackpadPinch(s, ev);
			return;
		}

		if (!s.TrackpadActive)
		{
			return;
		}

		if (ev.EventType == PinchEvent::Type::Update)
		{
			updateTrackpadPinch(s, ev);
			ev.StopPropagation = true;
			ev.PreventDefault = true;
			return;
		}

		endTrackpadPinch(s);
	}

	void cancelPinch(const std::shared_ptr<PinchHookState>& state)
	{
		if (state->Active || state->TrackpadActive)
		{
			finishPinch(state, true);
		}
	}

	auto usePinchImpl(
		const PinchOptions& options,
		bool trackScale,
		bool trackRotation
	) -> PinchResult
	{
		auto& f = mocca::detail::currentFrame();
		std::uint32_t hook = f.NextHook++;
		mocca::detail::HookStore* store = f.Store;
		mocca::detail::NodeId id = f.Component;

		PinchOptions opts = options;
		if (opts.MaxScale <= 0.0F)
		{
			opts.MaxScale = 1.0e30F;
		}

		auto& slot = store->GetOrCreate<std::shared_ptr<PinchHookState>>(
			id,
			hook,
			std::shared_ptr<PinchHookState>{}
		);

		if (!slot)
		{
			slot = createPinchState(store, id, hook);

			auto state = slot;
			store->PushUnmount(
				id,
				[state]() -> void { detachPinchState(state); }
			);
		}

		slot->Store = store;
		slot->Id = id;
		slot->Hook = hook;
		slot->Ref = options.Ref;
		slot->Options = std::move(opts);
		slot->TrackScale = trackScale;
		slot->TrackRotation = trackRotation;
		auto state = slot;

		auto downHandler = on(
			events::PointerDown,
			[state](PointerEvent& ev) -> void { pinchPointerDown(*state, ev); }
		);

		auto moveHandler = on(
			events::PointerMove,
			[state](PointerEvent& ev) -> void { pinchPointerMove(state, ev); }
		);

		auto endHandler = on(
			events::PointerUp,
			[state](PointerEvent& ev) -> void
			{
				if (pinchPointerRelease(state, ev.PointerId, false))
				{
					ev.StopPropagation = true;
					ev.PreventDefault = true;
				}
			}
		);

		auto cancelHandler = on(
			events::PointerCancel,
			[state](PointerEvent& ev) -> void
			{ pinchPointerRelease(state, ev.PointerId, true); }
		);

		auto trackpadHandler = on(
			events::Pinch,
			[state](PinchEvent& ev) -> void { trackpadPinch(*state, ev); }
		);

		return PinchResult{
			.Scale = anim::MotionValue<double>{slot->ScaleState},
			.Rotation = anim::MotionValue<double>{slot->RotationState},
			.Origin = anim::MotionValue<Vector2>{slot->OriginState},
			.Active = anim::MotionValue<bool>{slot->ActiveState},
			.Events =
				EventView{
					std::move(downHandler),
					std::move(moveHandler),
					std::move(endHandler),
					std::move(cancelHandler),
					std::move(trackpadHandler),
				},
			.Cancel = [state]() -> void { cancelPinch(state); },
		};
	}
	struct TapHookState
	{
	public:
		mocca::detail::HookStore* Store = nullptr;
		mocca::detail::NodeId Id = 0;
		std::uint32_t AnimHook = 0;
		NodeRef* Ref = nullptr;
		TapOptions Options;
		bool Active = false;
		bool Dead = false;
		std::uint32_t PointerId = 0;
		Vector2 Start{};
		Vector2 Current{};
		double StartTime = 0.0;
		std::uint64_t Owner = 0;
		bool HasLastTap = false;
		Vector2 LastTapPos{};
		double LastTapTime = 0.0;
		std::uint64_t TimerEpoch = 0;
		bool TimerActive = false;
		float TimerRemaining = 0.0F;
		PointerEvent PendingTap{};
	};

	auto cancelSingleTapTimer(TapHookState& state) -> void
	{
		state.TimerEpoch++;
		state.TimerActive = false;
	}

	auto scheduleSingleTap(
		const std::shared_ptr<TapHookState>& statePtr,
		float delaySeconds
	) -> void
	{
		TapHookState& state = *statePtr;
		state.TimerEpoch++;
		state.TimerRemaining = std::max(delaySeconds, 0.0F);
		state.TimerActive = true;
		if (state.TimerRemaining <= 0.0F)
		{
			state.TimerActive = false;
			state.HasLastTap = false;
			if (state.Options.OnTap)
			{
				state.Options.OnTap(state.PendingTap);
			}
			return;
		}

		std::uint64_t epoch = state.TimerEpoch;
		std::weak_ptr<TapHookState> weak = statePtr;
		state.Store->PushAnimation(
			state.Id,
			state.AnimHook,
			[weak, epoch](double dt) -> bool
			{
				auto state = weak.lock();
				if (!state || state->Dead || !state->TimerActive ||
					state->TimerEpoch != epoch)
				{
					return false;
				}
				state->TimerRemaining -= static_cast<float>(dt);
				if (state->TimerRemaining > 0.0F)
				{
					return true;
				}
				state->TimerActive = false;
				state->HasLastTap = false;
				if (state->Options.OnTap)
				{
					state->Options.OnTap(state->PendingTap);
				}
				return false;
			}
		);
	}

	auto claimTapGesture(TapHookState& s, std::uint32_t pointerId) -> bool
	{
		if (s.Ref == nullptr)
		{
			return true;
		}

		Surface* surface = s.Ref->Surface();
		return surface == nullptr || surface->ClaimGesture(pointerId, s.Owner);
	}

	void queueTapForDoubleTap(
		const std::shared_ptr<TapHookState>& statePtr,
		PointerEvent& ev,
		Vector2 pos,
		double now
	)
	{
		TapHookState& s = *statePtr;

		bool pairs = s.HasLastTap &&
					 (now - s.LastTapTime) <= s.Options.DoubleTapDelay &&
					 s.LastTapPos.Distance(pos) <= s.Options.MaxDistance;

		if (pairs)
		{
			cancelSingleTapTimer(s);
			s.HasLastTap = false;
			s.Options.OnDoubleTap(ev);
			return;
		}

		s.HasLastTap = true;
		s.LastTapPos = pos;
		s.LastTapTime = now;
		s.PendingTap = ev;
		scheduleSingleTap(statePtr, s.Options.DoubleTapDelay);
	}

	void tapPointerDown(TapHookState& s, PointerEvent& ev)
	{
		if (ev.Button != 0 || !ev.IsPrimary || s.Active)
		{
			return;
		}

		if (s.Ref != nullptr && !s.Ref->Valid())
		{
			return;
		}

		s.Active = true;
		s.PointerId = ev.PointerId;
		s.Start = {.X = ev.X, .Y = ev.Y};
		s.Current = s.Start;
		s.StartTime = currentSeconds();
	}

	void tapPointerMove(TapHookState& s, PointerEvent& ev)
	{
		if (!s.Active || ev.PointerId != s.PointerId)
		{
			return;
		}

		s.Current = {.X = ev.X, .Y = ev.Y};

		if (s.Start.Distance(s.Current) > s.Options.MaxDistance)
		{
			s.Active = false;
		}
	}

	void tapPointerUp(
		const std::shared_ptr<TapHookState>& statePtr,
		PointerEvent& ev
	)
	{
		TapHookState& s = *statePtr;

		if (!s.Active || ev.PointerId != s.PointerId)
		{
			return;
		}

		s.Active = false;

		Vector2 pos{.X = ev.X, .Y = ev.Y};
		double now = currentSeconds();

		if (s.Start.Distance(pos) > s.Options.MaxDistance)
		{
			return;
		}

		if ((now - s.StartTime) > s.Options.MaxDuration)
		{
			return;
		}

		if (!claimTapGesture(s, ev.PointerId))
		{
			return;
		}

		if (s.Options.OnDoubleTap)
		{
			queueTapForDoubleTap(statePtr, ev, pos, now);
			return;
		}

		if (s.Options.OnTap)
		{
			s.Options.OnTap(ev);
		}
	}

	void tapPointerCancel(TapHookState& s, const PointerEvent& ev)
	{
		if (s.Active && ev.PointerId == s.PointerId)
		{
			s.Active = false;
		}
	}

	void detachTapState(const std::shared_ptr<TapHookState>& state)
	{
		state->Dead = true;
		state->Active = false;
		state->TimerEpoch++;
		state->TimerActive = false;
	}

	auto useTapImpl(const TapOptions& options) -> EventView
	{
		auto& f = mocca::detail::currentFrame();
		std::uint32_t hook = f.NextHook++;
		std::uint32_t animHook = f.NextHook++;
		mocca::detail::HookStore* store = f.Store;
		mocca::detail::NodeId id = f.Component;

		auto& slot = store->GetOrCreate<std::shared_ptr<TapHookState>>(
			id,
			hook,
			std::shared_ptr<TapHookState>{}
		);
		if (!slot)
		{
			slot = std::make_shared<TapHookState>();
			slot->Owner = nextGestureOwner();

			auto state = slot;
			store->PushUnmount(
				id,
				[state]() -> void { detachTapState(state); }
			);
		}

		slot->Store = store;
		slot->Id = id;
		slot->AnimHook = animHook;
		slot->Ref = options.Ref;
		slot->Options = options;
		auto state = slot;

		auto downHandler = on(
			events::PointerDown,
			[state](PointerEvent& ev) -> void { tapPointerDown(*state, ev); }
		);

		auto moveHandler = on(
			events::PointerMove,
			[state](PointerEvent& ev) -> void { tapPointerMove(*state, ev); }
		);

		auto upHandler = on(
			events::PointerUp,
			[state](PointerEvent& ev) -> void { tapPointerUp(state, ev); }
		);

		auto cancelHandler = on(
			events::PointerCancel,
			[state](PointerEvent& ev) -> void { tapPointerCancel(*state, ev); }
		);

		return EventView{
			std::move(downHandler),
			std::move(moveHandler),
			std::move(upHandler),
			std::move(cancelHandler),
		};
	}

	struct LongPressHookState
	{
	public:
		mocca::detail::HookStore* Store = nullptr;
		mocca::detail::NodeId Id = 0;
		std::uint32_t AnimHook = 0;
		NodeRef* Ref = nullptr;
		LongPressOptions Options;
		bool Active = false;
		bool Dead = false;
		std::uint32_t PointerId = 0;
		Vector2 Start{};
		Vector2 Current{};
		std::uint64_t Owner = 0;
		std::uint64_t TimerEpoch = 0;
		bool TimerActive = false;
		float TimerRemaining = 0.0F;
		PointerEvent LastEvent{};
	};

	auto cancelLongPressTimer(LongPressHookState& state) -> void
	{
		state.TimerEpoch++;
		state.TimerActive = false;
	}

	auto scheduleLongPress(const std::shared_ptr<LongPressHookState>& statePtr)
		-> void
	{
		LongPressHookState& state = *statePtr;
		state.TimerEpoch++;
		state.TimerRemaining = std::max(state.Options.Duration, 0.0F);
		state.TimerActive = true;
		std::uint64_t epoch = state.TimerEpoch;
		std::weak_ptr<LongPressHookState> weak = statePtr;
		state.Store->PushAnimation(
			state.Id,
			state.AnimHook,
			[weak, epoch](double dt) -> bool
			{
				auto state = weak.lock();
				if (!state || state->Dead || !state->Active ||
					!state->TimerActive || state->TimerEpoch != epoch)
				{
					return false;
				}
				state->TimerRemaining -= static_cast<float>(dt);
				if (state->TimerRemaining > 0.0F)
				{
					return true;
				}
				state->TimerActive = false;
				if (state->Ref != nullptr)
				{
					if (Surface* surface = state->Ref->Surface();
						surface != nullptr &&
						!surface->ClaimGesture(state->PointerId, state->Owner))
					{
						state->Active = false;
						return false;
					}
					if (auto* node = resolveNode(state->Ref);
						node != nullptr && node->Surface != nullptr)
					{
						node->Surface->TryCapturePointer(
							node->Id,
							state->PointerId
						);
					}
				}
				state->Active = false;
				if (state->Options.OnLongPress)
				{
					state->Options.OnLongPress(state->LastEvent);
				}
				return false;
			}
		);
	}

	auto useLongPressImpl(const LongPressOptions& options) -> EventView
	{
		auto& f = mocca::detail::currentFrame();
		std::uint32_t hook = f.NextHook++;
		std::uint32_t animHook = f.NextHook++;
		mocca::detail::HookStore* store = f.Store;
		mocca::detail::NodeId id = f.Component;

		auto& slot = store->GetOrCreate<std::shared_ptr<LongPressHookState>>(
			id,
			hook,
			std::shared_ptr<LongPressHookState>{}
		);
		if (!slot)
		{
			slot = std::make_shared<LongPressHookState>();
			slot->Owner = nextGestureOwner();

			auto state = slot;
			store->PushUnmount(
				id,
				[state]() -> void
				{
					state->Dead = true;
					state->Active = false;
					state->TimerEpoch++;
					state->TimerActive = false;
				}
			);
		}

		slot->Store = store;
		slot->Id = id;
		slot->AnimHook = animHook;
		slot->Ref = options.Ref;
		slot->Options = options;
		auto state = slot;

		auto downHandler = on(
			events::PointerDown,
			[state](PointerEvent& ev) -> void
			{
				LongPressHookState& s = *state;
				if (ev.Button != 0 || !ev.IsPrimary || s.Active)
				{
					return;
				}
				if (s.Ref != nullptr && !s.Ref->Valid())
				{
					return;
				}
				s.Active = true;
				s.PointerId = ev.PointerId;
				s.Start = {.X = ev.X, .Y = ev.Y};
				s.Current = s.Start;
				s.LastEvent = ev;
				scheduleLongPress(state);
			}
		);

		auto moveHandler = on(
			events::PointerMove,
			[state](PointerEvent& ev) -> void
			{
				LongPressHookState& s = *state;
				if (!s.Active || ev.PointerId != s.PointerId)
				{
					return;
				}
				s.Current = {.X = ev.X, .Y = ev.Y};
				s.LastEvent = ev;
				if (s.Start.Distance(s.Current) > s.Options.MaxDistance)
				{
					s.Active = false;
					cancelLongPressTimer(s);
				}
			}
		);

		auto upHandler = on(
			events::PointerUp,
			[state](PointerEvent& ev) -> void
			{
				LongPressHookState& s = *state;
				if (ev.PointerId != s.PointerId)
				{
					return;
				}
				s.Active = false;
				cancelLongPressTimer(s);
			}
		);

		auto cancelHandler = on(
			events::PointerCancel,
			[state](PointerEvent& ev) -> void
			{
				LongPressHookState& s = *state;
				if (ev.PointerId != s.PointerId)
				{
					return;
				}
				s.Active = false;
				cancelLongPressTimer(s);
			}
		);

		return EventView{
			std::move(downHandler),
			std::move(moveHandler),
			std::move(upHandler),
			std::move(cancelHandler),
		};
	}

	auto useTap(const TapOptions& options) -> EventView
	{
		return useTapImpl(options);
	}

	auto useLongPress(const LongPressOptions& options) -> EventView
	{
		return useLongPressImpl(options);
	}
}
