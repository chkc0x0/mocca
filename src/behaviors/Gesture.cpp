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

	auto capturePointer(PanHookState& state, std::uint32_t pointerId) -> void
	{
		auto* node = resolveNode(state.Options.Ref);
		if (node == nullptr || node->Surface == nullptr)
		{
			return;
		}
		node->Surface->CapturePointer(node->Id, pointerId);
		state.Captured = true;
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

	auto startSpring(
		const std::shared_ptr<PanHookState>& statePtr,
		Vector2 target,
		Vector2 velocity
	) -> void
	{
		PanHookState& state = *statePtr;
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
				state->Offset = offset;
				state->Velocity = {
					.X = springX.Velocity,
					.Y = springY.Velocity,
				};
				setMotionValue(state->OffsetState, offset);
				setMotionValue(state->VelocityState, state->Velocity);
				applyPanTranslate(*state);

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

				state->Offset = offset;
				state->Velocity = velocityState;
				setMotionValue(state->OffsetState, offset);
				setMotionValue(state->VelocityState, velocityState);
				applyPanTranslate(*state);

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

		velocity = axisLock(state.Options.Axis, velocity);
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
			startSpring(
				statePtr,
				clampToBounds(state.Options, state.BaseOffset),
				{}
			);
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
			slot = std::make_shared<PanHookState>();
			slot->OffsetState = std::make_shared<anim::ValueState<Vector2>>();
			slot->VelocityState = std::make_shared<anim::ValueState<Vector2>>();
			slot->DraggingState = std::make_shared<anim::ValueState<bool>>();
			slot->Owner = nextGestureOwner();
			mocca::detail::setupValueState(store, id, hook, slot->OffsetState);
			mocca::detail::setupValueState(
				store,
				id,
				hook,
				slot->VelocityState
			);
			mocca::detail::setupValueState(
				store,
				id,
				hook,
				slot->DraggingState
			);

			auto state = slot;
			store->PushUnmount(
				id,
				[state]() -> void
				{
					state->AnimEpoch++;
					if (state->Active)
					{
						releaseCapture(*state, state->Tracker.PointerId());
						releaseGesture(*state, state->Tracker.PointerId());
					}
					state->Active = false;
					state->Dragging = false;
					if (state->OffsetState)
					{
						state->OffsetState->Subscribers.clear();
						state->OffsetState->Dirty = nullptr;
						state->OffsetState->IsRenderingThis = nullptr;
						state->OffsetState->PushAnimation = nullptr;
					}
					if (state->VelocityState)
					{
						state->VelocityState->Subscribers.clear();
						state->VelocityState->Dirty = nullptr;
						state->VelocityState->IsRenderingThis = nullptr;
						state->VelocityState->PushAnimation = nullptr;
					}
					if (state->DraggingState)
					{
						state->DraggingState->Subscribers.clear();
						state->DraggingState->Dirty = nullptr;
						state->DraggingState->IsRenderingThis = nullptr;
						state->DraggingState->PushAnimation = nullptr;
					}
				}
			);
		}

		slot->Store = store;
		slot->Id = id;
		slot->AnimHook = animHook;
		slot->Options = std::move(opts);

		auto state = slot;
		auto cancelFn = [state]() -> void
		{
			if (state->Active)
			{
				PointerEvent synth{};
				synth.EventType = PointerEvent::Type::Cancel;
				synth.PointerId = state->Tracker.PointerId();
				synth.X = state->Tracker.Current().X;
				synth.Y = state->Tracker.Current().Y;
				finishPan(state, synth, true);
				return;
			}
			state->AnimEpoch++;
			state->AnimRunning = false;
			startSpring(
				state,
				clampToBounds(state->Options, state->BaseOffset),
				{}
			);
		};

		auto downHandler = on(
			events::PointerDown,
			[state](PointerEvent& ev) -> void
			{
				PanHookState& s = *state;
				if (ev.Button != 0 || !ev.IsPrimary || s.Active)
				{
					return;
				}
				if (s.Options.Ref != nullptr && !s.Options.Ref->Valid())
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
				s.BaseOffset = s.Offset;
				capturePointer(s, ev.PointerId);
			}
		);

		auto moveHandler = on(
			events::PointerMove,
			[state](PointerEvent& ev) -> void
			{
				PanHookState& s = *state;
				if (!s.Active || ev.PointerId != s.Tracker.PointerId())
				{
					return;
				}
				s.Tracker.Move(ev, currentSeconds());
				if (!s.Tracker.Dragging())
				{
					return;
				}
				if (!s.Dragging)
				{
					if (!claimGesture(s, ev.PointerId))
					{
						releaseCapture(s, ev.PointerId);
						s.Tracker.Cancel();
						s.Active = false;
						return;
					}
					s.Dragging = true;
					setMotionValue(s.DraggingState, true);
					applyDraggingState(s, true);
					if (s.Options.OnStart)
					{
						s.Options.OnStart();
					}
				}

				Vector2 delta = axisLock(s.Options.Axis, s.Tracker.Delta());
				Vector2 raw{
					.X = s.BaseOffset.X + delta.X,
					.Y = s.BaseOffset.Y + delta.Y,
				};
				Vector2 applied = constrainToOptions(s.Options, raw);
				Vector2 appliedDelta{
					.X = applied.X - s.Offset.X,
					.Y = applied.Y - s.Offset.Y,
				};
				Vector2 velocity =
					axisLock(s.Options.Axis, s.Tracker.Velocity());
				s.Offset = applied;
				s.Velocity = velocity;
				setMotionValue(s.OffsetState, applied);
				setMotionValue(s.VelocityState, velocity);
				applyPanTranslate(s);
				if (s.Options.OnMove)
				{
					s.Options.OnMove(applied, appliedDelta);
				}
				ev.PreventDefault = true;
				ev.StopPropagation = true;
			}
		);

		auto upHandler = on(
			events::PointerUp,
			[state](PointerEvent& ev) -> void
			{
				if (!state->Active ||
					ev.PointerId != state->Tracker.PointerId())
				{
					return;
				}
				bool wasDragging = state->Dragging;
				finishPan(state, ev, false);
				if (wasDragging)
				{
					ev.StopPropagation = true;
				}
			}
		);

		auto cancelHandler = on(
			events::PointerCancel,
			[state](PointerEvent& ev) -> void
			{
				if (!state->Active ||
					ev.PointerId != state->Tracker.PointerId())
				{
					return;
				}
				finishPan(state, ev, true);
			}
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
			.Cancel = std::move(cancelFn),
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
				TapHookState& s = *state;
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
				if (auto* node = resolveNode(s.Ref);
					node != nullptr && node->Surface != nullptr)
				{
					node->Surface->CapturePointer(node->Id, ev.PointerId);
				}
			}
		);

		auto moveHandler = on(
			events::PointerMove,
			[state](PointerEvent& ev) -> void
			{
				TapHookState& s = *state;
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
		);

		auto upHandler = on(
			events::PointerUp,
			[state](PointerEvent& ev) -> void
			{
				TapHookState& s = *state;
				if (!s.Active || ev.PointerId != s.PointerId)
				{
					return;
				}
				s.Active = false;
				Vector2 pos{.X = ev.X, .Y = ev.Y};
				double now = currentSeconds();
				bool movedTooFar = s.Start.Distance(pos) >
										 s.Options.MaxDistance;
				bool tooSlow = (now - s.StartTime) >
									 s.Options.MaxDuration;
				if (movedTooFar || tooSlow)
				{
					return;
				}

				if (s.Ref != nullptr)
				{
					if (Surface* surface = s.Ref->Surface();
						surface != nullptr &&
						!surface->ClaimGesture(ev.PointerId, s.Owner))
					{
						return;
					}
				}

				if (s.Options.OnDoubleTap)
				{
					if (s.HasLastTap &&
						(now - s.LastTapTime) <= s.Options.DoubleTapDelay &&
						s.LastTapPos.Distance(pos) <= s.Options.MaxDistance)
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
					scheduleSingleTap(state, s.Options.DoubleTapDelay);
					return;
				}

				if (s.Options.OnTap)
				{
					s.Options.OnTap(ev);
				}
			}
		);

		auto cancelHandler = on(
			events::PointerCancel,
			[state](PointerEvent& ev) -> void
			{
				TapHookState& s = *state;
				if (s.Active && ev.PointerId == s.PointerId)
				{
					s.Active = false;
				}
			}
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
				if (auto* node = resolveNode(s.Ref);
					node != nullptr && node->Surface != nullptr)
				{
					node->Surface->CapturePointer(node->Id, ev.PointerId);
				}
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
