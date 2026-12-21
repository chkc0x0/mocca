#pragma once
#include "core/Context.h"
#include "core/HookFrame.h"
#include "core/HookStore.h"
#include "core/Node.h"
#include "core/NodeRef.h"
#include "core/Surface.h"
#include "anim/Animate.h"
#include "anim/Value.h"
#include "input/Scroll.h"
#include <functional>
#include <memory>
#include <optional>
#include <type_traits>
#include <utility>

namespace mocca
{
	struct InViewOptions
	{
	public:
		float Threshold = 0.0F;
		bool Once = false;
		std::function<void()> OnEnter;
		std::function<void()> OnLeave;
	};

	struct InViewResult
	{
	public:
		anim::MotionValue<bool> InView;

		[[nodiscard]] auto Current() const -> bool
		{
			return InView.Get();
		}
	};

	struct ScrollValues
	{
	public:
		anim::MotionValue<float> X;
		anim::MotionValue<float> Y;
		anim::MotionValue<float> ProgressX;
		anim::MotionValue<float> ProgressY;
	};
}

namespace mocca::detail
{
	template <typename T>
	auto setupValueState(
		HookStore* store,
		NodeId id,
		std::uint32_t hook,
		const std::shared_ptr<anim::ValueState<T>>& state
	) -> void
	{
		state->Dirty = [store, id]() -> void { store->Touch(id); };
		state->IsRenderingThis = [store, id]() -> bool
		{
			return hasCurrentFrame() && currentFrame().Component == id &&
				   currentFrame().Store == store;
		};
		state->PushAnimation =
			[store, id, hook](std::function<bool(double)> fn) -> void
		{ store->PushAnimation(id, hook, std::move(fn)); };
	}

	template <typename T>
	auto cleanupValueState(
		HookStore* store,
		NodeId id,
		const std::shared_ptr<anim::ValueState<T>>& state
	) -> void
	{
		store->PushUnmount(
			id,
			[state]() -> void
			{
				state->AnimationActive = false;
				state->Animation.reset();
				state->Subscribers.clear();
				state->Dirty = nullptr;
				state->IsRenderingThis = nullptr;
				state->PushAnimation = nullptr;
			}
		);
	}

	template <typename T, typename R> struct TransformHookSlot
	{
	public:
		std::shared_ptr<anim::ValueState<R>> Out;
		std::shared_ptr<anim::ValueState<T>> Source;
		std::function<R(const T&)> Fn;
		std::optional<anim::Subscription> Sub;
	};

	template <typename T> struct SpringHookSlot
	{
	public:
		std::shared_ptr<anim::ValueState<T>> Out;
		std::shared_ptr<anim::ValueState<T>> Source;
		std::optional<anim::Subscription> Sub;
		anim::Curve Curve = anim::presets::springs::Smooth;
		float Duration = 0.2F;
	};

	template <typename T> struct VelocityHookSlot
	{
	public:
		std::shared_ptr<anim::ValueState<float>> Out;
		std::shared_ptr<anim::ValueState<T>> Source;
		std::optional<anim::Subscription> Sub;
		T LastValue{};
		double LastTime = 0.0;
		bool HasLast = false;
	};

	struct ScrollHookSlot
	{
	public:
		std::shared_ptr<anim::ValueState<float>> X;
		std::shared_ptr<anim::ValueState<float>> Y;
		std::shared_ptr<anim::ValueState<float>> ProgressX;
		std::shared_ptr<anim::ValueState<float>> ProgressY;
		NodeRef* Ref = nullptr;
		Context* Ctx = nullptr;
		bool Dead = false;
		float LastX = 0.0F;
		float LastY = 0.0F;
		float LastProgressX = 0.0F;
		float LastProgressY = 0.0F;
	};

	struct InViewHookSlot
	{
	public:
		std::shared_ptr<anim::ValueState<bool>> InView;
		NodeRef* Ref = nullptr;
		Context* Ctx = nullptr;
		bool Dead = false;
		float Threshold = 0.0F;
		bool Once = false;
		std::function<void()> OnEnter;
		std::function<void()> OnLeave;
		bool LastValue = false;
		bool Done = false;
	};

	struct TimeHookSlot
	{
	public:
		std::shared_ptr<anim::ValueState<float>> Seconds;
		bool Dead = false;
	};

	inline auto pollScroll(ScrollHookSlot& s, bool notify) -> void
	{
		float x = 0.0F;
		float y = 0.0F;
		float progressX = 0.0F;
		float progressY = 0.0F;

		if (s.Ctx != nullptr && s.Ref != nullptr && s.Ref->Valid())
		{
			if (Node* node = s.Ctx->FindNodeById(s.Ref->Id()))
			{
				Node* scrollable = findScrollableAncestor(node);
				if (scrollable == nullptr)
				{
					scrollable = node;
				}
				if (scrollable != nullptr)
				{
					ScrollEvent m = scrollMetrics(scrollable);
					x = m.OffsetX;
					y = m.OffsetY;
					progressX = m.MaxX > 0.0F ? x / m.MaxX : 0.0F;
					progressY = m.MaxY > 0.0F ? y / m.MaxY : 0.0F;
				}
			}
		}

		auto apply = [notify](
						 const std::shared_ptr<anim::ValueState<float>>& state,
						 float& last,
						 float next
					 ) -> void
		{
			if (!state || anim::valueEquals(last, next))
			{
				return;
			}
			last = next;
			state->Value = next;
			if (notify)
			{
				anim::notifyValue(*state, next);
			}
		};

		apply(s.X, s.LastX, x);
		apply(s.Y, s.LastY, y);
		apply(s.ProgressX, s.LastProgressX, progressX);
		apply(s.ProgressY, s.LastProgressY, progressY);
	}

	inline auto computeInView(NodeRef& ref, Context* ctx, float threshold)
		-> bool
	{
		if (ctx == nullptr || !ref.Valid())
		{
			return false;
		}
		Node* node = ctx->FindNodeById(ref.Id());
		if (node == nullptr || node->Life != NodeLife::Alive)
		{
			return false;
		}

		Rectangle rect = node->YogaNode != nullptr ? paintedRect(*node)
												   : node->SubtreeBounds;
		if (rect.Width <= 0.0F || rect.Height <= 0.0F)
		{
			return false;
		}

		Rectangle visible = rect;
		if (auto* surface = ref.Surface())
		{
			SurfaceDesc desc = surface->GetDescriptor();
			Rectangle viewport{
				.X = 0.0F,
				.Y = 0.0F,
				.Width = desc.Width,
				.Height = desc.Height,
			};
			visible = visible.Intersect(viewport);
		}
		for (Node* parent = node->Parent; parent != nullptr;
			 parent = parent->Parent)
		{
			if (!parent->IsBox() || parent->YogaNode == nullptr)
			{
				continue;
			}
			auto overflow =
				parent->ResolveStyle().Get<styles::StyleProperty::Overflow>();
			if (overflow == styles::OverflowType::Hidden ||
				overflow == styles::OverflowType::Scroll)
			{
				visible = visible.Intersect(paintedRect(*parent));
			}
		}

		if (visible.Width <= 0.0F || visible.Height <= 0.0F)
		{
			return false;
		}
		float area = rect.Width * rect.Height;
		float visibleArea = visible.Width * visible.Height;
		float fraction = area > 0.0F ? visibleArea / area : 0.0F;
		return fraction > 0.0F && fraction >= threshold;
	}

	inline auto pollInView(InViewHookSlot& s, bool notify) -> void
	{
		if (s.Dead)
		{
			return;
		}

		bool visible = s.Ref != nullptr &&
					   computeInView(*s.Ref, s.Ctx, s.Threshold);
		if (s.Done)
		{
			visible = true;
		}
		else if (visible && s.Once)
		{
			s.Done = true;
		}

		if (visible == s.LastValue)
		{
			return;
		}
		s.LastValue = visible;
		if (s.InView)
		{
			s.InView->Value = visible;
			if (notify)
			{
				anim::notifyValue(*s.InView, visible);
			}
		}
		if (notify)
		{
			if (visible && s.OnEnter)
			{
				s.OnEnter();
			}
			else if (!visible && s.OnLeave)
			{
				s.OnLeave();
			}
		}
	}
}

namespace mocca
{
	template <typename T> auto useMotionValue(T initial) -> anim::MotionValue<T>
	{
		auto& f = detail::currentFrame();
		std::uint32_t hook = f.NextHook++;
		detail::HookStore* store = f.Store;
		detail::NodeId id = f.Component;

		using State = anim::ValueState<T>;
		auto& slot = store->GetOrCreate<std::shared_ptr<State>>(
			id,
			hook,
			std::shared_ptr<State>{}
		);
		if (!slot)
		{
			slot = std::make_shared<State>();
			slot->Value = std::move(initial);
			detail::cleanupValueState(store, id, slot);
		}
		detail::setupValueState(store, id, hook, slot);
		return anim::MotionValue<T>{slot};
	}

	template <typename T, typename Fn>
	auto useTransform(anim::MotionValue<T> source, Fn fn)
	{
		using R = std::invoke_result_t<Fn&, const T&>;

		auto& f = detail::currentFrame();
		std::uint32_t hook = f.NextHook++;
		detail::HookStore* store = f.Store;
		detail::NodeId id = f.Component;

		using Slot = detail::TransformHookSlot<T, R>;
		auto& slot = store->GetOrCreate<std::shared_ptr<Slot>>(
			id,
			hook,
			std::shared_ptr<Slot>{}
		);

		if (!slot)
		{
			slot = std::make_shared<Slot>();
			slot->Out = std::make_shared<anim::ValueState<R>>();
			slot->Source = source.State();
			slot->Fn = std::function<R(const T&)>(fn);
			slot->Out->Value = slot->Source ? slot->Fn(slot->Source->Value)
											: R{};

			store->PushUnmount(
				id,
				[slot]() -> void
				{
					if (slot->Sub)
					{
						slot->Sub->Cancel();
						slot->Sub.reset();
					}
					if (slot->Out)
					{
						slot->Out->Subscribers.clear();
						slot->Out->Dirty = nullptr;
						slot->Out->IsRenderingThis = nullptr;
						slot->Out->PushAnimation = nullptr;
					}
				}
			);
		}

		detail::setupValueState(store, id, hook, slot->Out);
		slot->Fn = std::function<R(const T&)>(fn);

		auto srcState = source.State();
		if (srcState && slot->Source != srcState)
		{
			if (slot->Sub)
			{
				slot->Sub->Cancel();
				slot->Sub.reset();
			}
			slot->Source = srcState;
		}

		if (srcState && slot->Source && !slot->Sub.has_value())
		{
			std::weak_ptr<anim::ValueState<R>> weakOut = slot->Out;
			std::weak_ptr<Slot> weakSlot = slot;
			slot->Sub.emplace(
				anim::MotionValue<T>{srcState}.OnChange(
					[weakOut, weakSlot](const T& value) -> void
					{
						auto out = weakOut.lock();
						auto s = weakSlot.lock();
						if (!out || !s)
						{
							return;
						}
						R next = s->Fn(value);
						if (anim::valueEquals(out->Value, next))
						{
							return;
						}
						out->Value = next;
						anim::notifyValue(*out, out->Value);
					}
				)
			);
		}

		if (slot->Source && slot->Fn)
		{
			R next = slot->Fn(slot->Source->Value);
			if (!anim::valueEquals(slot->Out->Value, next))
			{
				slot->Out->Value = next;
			}
		}

		return anim::MotionValue<R>{slot->Out};
	}

	template <typename T>
	auto useSpring(
		anim::MotionValue<T> source,
		anim::Curve curve = anim::presets::springs::Smooth,
		float duration = 0.2F
	) -> anim::MotionValue<T>
	{
		auto& f = detail::currentFrame();
		std::uint32_t hook = f.NextHook++;
		detail::HookStore* store = f.Store;
		detail::NodeId id = f.Component;

		using Slot = detail::SpringHookSlot<T>;
		auto& slot = store->GetOrCreate<std::shared_ptr<Slot>>(
			id,
			hook,
			std::shared_ptr<Slot>{}
		);

		if (!slot)
		{
			slot = std::make_shared<Slot>();
			slot->Out = std::make_shared<anim::ValueState<T>>();
			slot->Source = source.State();
			if (slot->Source)
			{
				slot->Out->Value = slot->Source->Value;
			}

			store->PushUnmount(
				id,
				[slot]() -> void
				{
					if (slot->Sub)
					{
						slot->Sub->Cancel();
						slot->Sub.reset();
					}
					if (slot->Out)
					{
						slot->Out->AnimationActive = false;
						slot->Out->Animation.reset();
						slot->Out->Subscribers.clear();
						slot->Out->Dirty = nullptr;
						slot->Out->IsRenderingThis = nullptr;
						slot->Out->PushAnimation = nullptr;
					}
				}
			);
		}

		detail::setupValueState(store, id, hook, slot->Out);
		slot->Curve = curve;
		slot->Duration = duration;

		auto srcState = source.State();
		if (srcState && slot->Source != srcState)
		{
			if (slot->Sub)
			{
				slot->Sub->Cancel();
				slot->Sub.reset();
			}
			slot->Source = srcState;
			slot->Out->Value = srcState->Value;
		}

		if (srcState && !slot->Sub.has_value())
		{
			std::weak_ptr<Slot> weakSlot = slot;
			slot->Sub.emplace(
				anim::MotionValue<T>{srcState}.OnChange(
					[weakSlot](const T& value) -> void
					{
						auto s = weakSlot.lock();
						if (!s || !s->Out)
						{
							return;
						}
						anim::MotionValue<T> out{s->Out};
						out.AnimateTo(
							value,
							anim::Easing(s->Curve),
							s->Duration,
							anim::RecordOptions{}
						);
					}
				)
			);
		}

		return anim::MotionValue<T>{slot->Out};
	}

	template <typename T>
		requires std::is_arithmetic_v<T>
	auto useVelocity(anim::MotionValue<T> source) -> anim::MotionValue<float>
	{
		auto& f = detail::currentFrame();
		std::uint32_t hook = f.NextHook++;
		detail::HookStore* store = f.Store;
		detail::NodeId id = f.Component;

		using Slot = detail::VelocityHookSlot<T>;
		auto& slot = store->GetOrCreate<std::shared_ptr<Slot>>(
			id,
			hook,
			std::shared_ptr<Slot>{}
		);

		if (!slot)
		{
			slot = std::make_shared<Slot>();
			slot->Out = std::make_shared<anim::ValueState<float>>();
			slot->Source = source.State();
			if (slot->Source)
			{
				slot->LastValue = slot->Source->Value;
			}

			store->PushUnmount(
				id,
				[slot]() -> void
				{
					if (slot->Sub)
					{
						slot->Sub->Cancel();
						slot->Sub.reset();
					}
					if (slot->Out)
					{
						slot->Out->Subscribers.clear();
						slot->Out->Dirty = nullptr;
						slot->Out->IsRenderingThis = nullptr;
						slot->Out->PushAnimation = nullptr;
					}
				}
			);
		}

		detail::setupValueState(store, id, hook, slot->Out);

		auto srcState = source.State();
		if (srcState && slot->Source != srcState)
		{
			if (slot->Sub)
			{
				slot->Sub->Cancel();
				slot->Sub.reset();
			}
			slot->Source = srcState;
			slot->LastValue = srcState->Value;
			slot->HasLast = false;
		}

		if (srcState && !slot->Sub.has_value())
		{
			std::weak_ptr<Slot> weakSlot = slot;
			slot->Sub.emplace(
				anim::MotionValue<T>{srcState}.OnChange(
					[weakSlot](const T& value) -> void
					{
						auto s = weakSlot.lock();
						if (!s || !s->Out)
						{
							return;
						}
						double now = useContext() != nullptr
										 ? useContext()->TimeMs() / 1000.0
										 : 0.0;
						if (s->HasLast && now > s->LastTime)
						{
							float velocity =
								(static_cast<float>(value) -
								 static_cast<float>(s->LastValue)) /
								static_cast<float>(now - s->LastTime);
							s->Out->Value = velocity;
							anim::notifyValue(*s->Out, velocity);
						}
						s->LastValue = value;
						s->LastTime = now;
						s->HasLast = true;
					}
				)
			);
		}

		return anim::MotionValue<float>{slot->Out};
	}

	inline auto useScroll(NodeRef* ref) -> ScrollValues
	{
		auto& f = detail::currentFrame();
		std::uint32_t hook = f.NextHook++;
		std::uint32_t pollHook = f.NextHook++;
		detail::HookStore* store = f.Store;
		detail::NodeId id = f.Component;

		auto& slot =
			store->GetOrCreate<std::shared_ptr<detail::ScrollHookSlot>>(
				id,
				hook,
				std::shared_ptr<detail::ScrollHookSlot>{}
			);

		if (!slot)
		{
			slot = std::make_shared<detail::ScrollHookSlot>();
			slot->X = std::make_shared<anim::ValueState<float>>();
			slot->Y = std::make_shared<anim::ValueState<float>>();
			slot->ProgressX = std::make_shared<anim::ValueState<float>>();
			slot->ProgressY = std::make_shared<anim::ValueState<float>>();
			detail::setupValueState(store, id, hook, slot->X);
			detail::setupValueState(store, id, hook, slot->Y);
			detail::setupValueState(store, id, hook, slot->ProgressX);
			detail::setupValueState(store, id, hook, slot->ProgressY);
			store->PushUnmount(
				id,
				[slot]() -> void
				{
					slot->Dead = true;
					for (auto* state : {
							 &slot->X,
							 &slot->Y,
							 &slot->ProgressX,
							 &slot->ProgressY,
						 })
					{
						if (*state)
						{
							(*state)->Subscribers.clear();
							(*state)->Dirty = nullptr;
							(*state)->IsRenderingThis = nullptr;
							(*state)->PushAnimation = nullptr;
						}
					}
				}
			);
		}

		slot->Ctx = useContext();
		slot->Ref = ref;
		detail::pollScroll(*slot, false);

		std::weak_ptr<detail::ScrollHookSlot> weakSlot = slot;
		store->PushAnimation(
			id,
			pollHook,
			[weakSlot](double dt) -> bool
			{
				(void)dt;
				auto s = weakSlot.lock();
				if (!s || s->Dead)
				{
					return false;
				}
				detail::pollScroll(*s, true);
				return true;
			}
		);

		return ScrollValues{
			.X = anim::MotionValue<float>{slot->X},
			.Y = anim::MotionValue<float>{slot->Y},
			.ProgressX = anim::MotionValue<float>{slot->ProgressX},
			.ProgressY = anim::MotionValue<float>{slot->ProgressY},
		};
	}

	inline auto useInView(NodeRef* ref, InViewOptions opts = {}) -> InViewResult
	{
		auto& f = detail::currentFrame();
		std::uint32_t hook = f.NextHook++;
		std::uint32_t pollHook = f.NextHook++;
		detail::HookStore* store = f.Store;
		detail::NodeId id = f.Component;

		auto& slot =
			store->GetOrCreate<std::shared_ptr<detail::InViewHookSlot>>(
				id,
				hook,
				std::shared_ptr<detail::InViewHookSlot>{}
			);

		if (!slot)
		{
			slot = std::make_shared<detail::InViewHookSlot>();
			slot->InView = std::make_shared<anim::ValueState<bool>>();
			detail::setupValueState(store, id, hook, slot->InView);
			store->PushUnmount(
				id,
				[slot]() -> void
				{
					slot->Dead = true;
					if (slot->InView)
					{
						slot->InView->Subscribers.clear();
						slot->InView->Dirty = nullptr;
						slot->InView->IsRenderingThis = nullptr;
						slot->InView->PushAnimation = nullptr;
					}
				}
			);
		}

		slot->Ctx = useContext();
		slot->Ref = ref;
		slot->Threshold = opts.Threshold;
		slot->Once = opts.Once;
		slot->OnEnter = std::move(opts.OnEnter);
		slot->OnLeave = std::move(opts.OnLeave);
		detail::pollInView(*slot, false);

		std::weak_ptr<detail::InViewHookSlot> weakSlot = slot;
		store->PushAnimation(
			id,
			pollHook,
			[weakSlot](double dt) -> bool
			{
				(void)dt;
				auto s = weakSlot.lock();
				if (!s || s->Dead)
				{
					return false;
				}
				detail::pollInView(*s, true);
				return true;
			}
		);

		return InViewResult{
			.InView = anim::MotionValue<bool>{slot->InView},
		};
	}

	inline auto useTime() -> anim::MotionValue<float>
	{
		auto& f = detail::currentFrame();
		std::uint32_t hook = f.NextHook++;
		std::uint32_t pollHook = f.NextHook++;
		detail::HookStore* store = f.Store;
		detail::NodeId id = f.Component;

		auto& slot = store->GetOrCreate<std::shared_ptr<detail::TimeHookSlot>>(
			id,
			hook,
			std::shared_ptr<detail::TimeHookSlot>{}
		);

		if (!slot)
		{
			slot = std::make_shared<detail::TimeHookSlot>();
			slot->Seconds = std::make_shared<anim::ValueState<float>>();
			detail::setupValueState(store, id, hook, slot->Seconds);
			store->PushUnmount(
				id,
				[slot]() -> void
				{
					slot->Dead = true;
					if (slot->Seconds)
					{
						slot->Seconds->Subscribers.clear();
						slot->Seconds->Dirty = nullptr;
						slot->Seconds->IsRenderingThis = nullptr;
						slot->Seconds->PushAnimation = nullptr;
					}
				}
			);
		}

		std::weak_ptr<detail::TimeHookSlot> weakSlot = slot;
		store->PushAnimation(
			id,
			pollHook,
			[weakSlot](double dt) -> bool
			{
				auto s = weakSlot.lock();
				if (!s || s->Dead || !s->Seconds)
				{
					return false;
				}
				float next = s->Seconds->Value + static_cast<float>(dt);
				s->Seconds->Value = next;
				anim::notifyValue(*s->Seconds, next);
				return true;
			}
		);

		return anim::MotionValue<float>{slot->Seconds};
	}

	template <typename Fn> inline void useAnimationFrame(Fn fn)
	{
		auto& f = detail::currentFrame();
		std::uint32_t hook = f.NextHook++;
		detail::HookStore* store = f.Store;
		detail::NodeId id = f.Component;

		store->PushAnimation(
			id,
			hook,
			[fn = std::move(fn)](double dt) -> bool
			{
				fn(static_cast<float>(dt));
				return true;
			}
		);
	}

	class AnimateScope
	{
	public:
		explicit AnimateScope(
			std::shared_ptr<std::vector<anim::AnimationHandle>> handles
		)
			: _handles(std::move(handles))
		{
		}

		auto operator()(
			NodeRef* node,
			std::initializer_list<styles::StyleEntry> goals,
			const anim::AnimateOptions& opts = {}
		) -> anim::AnimationHandle
		{
			auto handle = anim::animate(node, goals, opts);
			if (_handles)
			{
				_handles->push_back(handle);
			}
			return handle;
		}

		auto operator()(
			NodeRef* node,
			std::span<const anim::AnimateTarget> targets,
			const anim::AnimateOptions& opts = {}
		) -> anim::AnimationHandle
		{
			auto handle = anim::animate(node, targets, opts);
			if (_handles)
			{
				_handles->push_back(handle);
			}
			return handle;
		}

		void StopAll()
		{
			if (!_handles)
			{
				return;
			}
			for (auto& handle : *_handles)
			{
				handle.Stop();
			}
			_handles->clear();
		}

	private:
		std::shared_ptr<std::vector<anim::AnimationHandle>> _handles;
	};

	inline auto useAnimate() -> AnimateScope
	{
		auto& f = detail::currentFrame();
		std::uint32_t hook = f.NextHook++;
		detail::HookStore* store = f.Store;
		detail::NodeId id = f.Component;

		auto& handles = store->GetOrCreate<
			std::shared_ptr<std::vector<anim::AnimationHandle>>>(
			id,
			hook,
			std::shared_ptr<std::vector<anim::AnimationHandle>>{}
		);
		if (!handles)
		{
			handles = std::make_shared<std::vector<anim::AnimationHandle>>();
			store->PushUnmount(
				id,
				[handles]() -> void
				{
					for (auto& handle : *handles)
					{
						handle.Stop();
					}
					handles->clear();
				}
			);
		}
		return AnimateScope{handles};
	}
}
