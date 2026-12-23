#pragma once
#include "Context.h"
#include "Application.h"
#include "HookStore.h"
#include "HookFrame.h"
#include "NodeRef.h"
#include "anim/AnimatedValue.h"
#include "anim/Presets.h"
#include <memory>

namespace mocca
{
	template <typename T> struct Ref
	{
		T& Current;

		auto operator->() -> T*
		{
			return std::addressof(Current);
		}
		auto operator->() const -> const T*
		{
			return std::addressof(Current);
		}
		auto operator*() -> T&
		{
			return Current;
		}
		auto operator*() const -> const T&
		{
			return Current;
		}
	};

	namespace detail
	{
		template <typename T> struct KeyframesSlot
		{
		public:
			anim::Track<T> State;
			bool Initialized = false;
		};
	}

	struct AnimationOptions
	{
	public:
		anim::Curve Curve = anim::presets::springs::Smooth;
		float Duration = 0.2F;
		float Delay = 0.0F;
		std::int32_t Repeat = 0;
		anim::RepeatType RepeatType = anim::RepeatType::Loop;
		float RepeatDelay = 0.0F;
		bool ForceMotion = false;
		std::function<void()> OnComplete;
	};

	template <typename T> struct AnimationControl
	{
	private:
		detail::HookStore* _store;
		detail::NodeId _id;
		std::uint32_t _hook;
		bool _trackSlot;

	public:
		AnimationControl(
			detail::HookStore* store,
			detail::NodeId id,
			std::uint32_t hook,
			bool trackSlot = false
		)
			: _store(store), _id(id), _hook(hook), _trackSlot(trackSlot) {};

		void operator()(T target) const
		{
			if (_trackSlot)
			{
				Jump(std::move(target));
				return;
			}
			_store->Mutate<anim::AnimatedValue<T>>(
				_id,
				_hook,
				[&](anim::AnimatedValue<T>& a) -> auto
				{ a.Start(target, a.Duration, a.Easing); }
			);
		}

		void Stop() const
		{
			if (_trackSlot)
			{
				_store->Mutate<detail::KeyframesSlot<T>>(
					_id,
					_hook,
					[](detail::KeyframesSlot<T>& slot) -> auto
					{ slot.State.Stop(); }
				);
			}
			else
			{
				_store->Mutate<anim::AnimatedValue<T>>(
					_id,
					_hook,
					[](anim::AnimatedValue<T>& a) -> auto { a.Stop(); }
				);
			}
		}

		void Jump(T value) const
		{
			if (_trackSlot)
			{
				_store->Mutate<detail::KeyframesSlot<T>>(
					_id,
					_hook,
					[&](detail::KeyframesSlot<T>& slot) -> auto
					{ slot.State.Jump(value); }
				);
			}
			else
			{
				_store->Mutate<anim::AnimatedValue<T>>(
					_id,
					_hook,
					[&](anim::AnimatedValue<T>& a) -> auto { a.Jump(value); }
				);
			}
		}

		void SetVelocity(float velocity) const
		{
			if (_trackSlot)
			{
				_store->Mutate<detail::KeyframesSlot<T>>(
					_id,
					_hook,
					[&](detail::KeyframesSlot<T>& slot) -> auto
					{ slot.State.Spring.Reset(velocity); }
				);
			}
			else
			{
				_store->Mutate<anim::AnimatedValue<T>>(
					_id,
					_hook,
					[&](anim::AnimatedValue<T>& a) -> auto
					{ a.Spring.Reset(velocity); }
				);
			}
		}

		[[nodiscard]] auto IsActive() const -> bool
		{
			if (_trackSlot)
			{
				return _store->Get<detail::KeyframesSlot<T>>(_id, _hook)
					.State.Active;
			}
			return _store->Get<anim::AnimatedValue<T>>(_id, _hook).Active;
		}
	};

	template <typename T> struct StateSetter
	{
	private:
		detail::HookStore* _store;
		detail::NodeId _id;
		std::uint32_t _hook;

	public:
		StateSetter(
			detail::HookStore* store,
			detail::NodeId id,
			std::uint32_t hook
		)
			: _store(store), _id(id), _hook(hook) {};

		void operator()(T v) const
		{
			_store->Set<T>(_id, _hook, std::move(v));
		}

		void operator()(const std::function<T(const T&)>& fn) const
		{
			T& current = _store->Get<T>(_id, _hook);
			_store->Set<T>(_id, _hook, fn(current));
		}

		[[nodiscard]] auto Current() const -> const T&
		{
			return _store->Get<T>(_id, _hook);
		}
	};

	template <typename T, typename U> struct StateDispatch
	{
	private:
		detail::HookStore* _store;
		detail::NodeId _id;
		std::uint32_t _hook;
		std::function<T(const T&, const U&)> _reducer;

	public:
		StateDispatch(
			detail::HookStore* store,
			detail::NodeId id,
			std::uint32_t hook,
			std::function<T(const T&, const U&)> reducer
		)
			: _store(store), _id(id), _hook(hook),
			  _reducer(std::move(reducer)) {};

		void operator()(U v) const
		{
			T& cur = _store->Get<T>(_id, _hook);
			_store->Set<T>(_id, _hook, _reducer(cur, v));
		}
	};

	namespace detail
	{
		template <typename Slot>
		auto depsChanged(Slot& slot, const std::vector<EffectDependency>& deps)
			-> bool
		{
			bool changed = !slot.HasRun || slot.LastDeps != deps;
			if (changed)
			{
				slot.LastDeps = deps;
			}
			return changed;
		}

		template <typename Fn>
		void
		runEffect(HookStore& store, NodeId id, std::uint32_t hook, Fn effect)
		{
			EffectSlot& s = store.GetEffectSlot(id, hook);

			auto old = std::move(s.Cleanup);
			s.Cleanup = nullptr;
			if (old)
			{
				old();
			}

			if constexpr (std::is_void_v<std::invoke_result_t<Fn>>)
			{
				effect();
			}
			else
			{
				s.Cleanup = effect();
			}
			s.HasRun = true;
		}

		template <bool Layout, typename Fn>
		void pushEffect(const HookFrame& f, std::uint32_t hook, Fn effect)
		{
			HookStore* store = f.Store;
			NodeId id = f.Component;

			auto cb = [store, id, hook, effect]() -> auto
			{ runEffect(*store, id, hook, effect); };

			if constexpr (Layout)
			{
				store->PushLayoutEffect(cb, f.CurrentSurface);
			}
			else
			{
				store->PushEffect(cb, f.CurrentSurface);
			}
		}
	}

	template <typename T>
	auto useState(T initial) -> std::pair<T&, StateSetter<T>>
	{
		auto& f = detail::currentFrame();
		std::uint32_t hook = f.NextHook++;

		T& value =
			f.Store->GetOrCreate<T>(f.Component, hook, std::move(initial));

		return {value, StateSetter<T>{f.Store, f.Component, hook}};
	}

	template <typename T, typename U>
	auto useReducer(
		std::function<T(const T&, const U&)> reducer,
		T initialArg,
		std::function<T(const T&)> init = nullptr
	) -> std::pair<T&, StateDispatch<T, U>>
	{
		auto& f = detail::currentFrame();
		std::uint32_t hook = f.NextHook++;
		detail::HookStore& store = *f.Store;

		T& value = store.Has(f.Component, hook)
					   ? store.Get<T>(f.Component, hook)
					   : store.Create<T>(
							 f.Component,
							 hook,
							 init ? init(initialArg) : initialArg
						 );

		return {
			value,
			StateDispatch<T, U>{
				&store,
				f.Component,
				hook,
				std::move(reducer),
			},
		};
	}

	template <typename T> auto useRef(T initial) -> Ref<T>
	{
		auto& f = detail::currentFrame();
		std::uint32_t hook = f.NextHook++;

		return Ref<T>{
			f.Store->GetOrCreate<T>(f.Component, hook, std::move(initial)),
		};
	}

	template <typename T> auto useRef() -> Ref<T>
	{
		auto& f = detail::currentFrame();
		std::uint32_t hook = f.NextHook++;

		return Ref<T>{f.Store->GetOrCreate<T>(f.Component, hook, T{})};
	}

	inline auto useNode() -> NodeRef*
	{
		return std::addressof(useRef<NodeRef>().Current);
	}

	template <typename... Args>
	auto deps(Args&&... args) -> std::vector<detail::EffectDependency>
	{
		return std::vector<detail::EffectDependency>{
			detail::EffectDependency::Make(std::forward<Args>(args))...
		};
	}

	template <typename Fn> void useEffect(Fn effect)
	{
		auto& f = detail::currentFrame();
		std::uint32_t hook = f.NextHook++;

		detail::pushEffect<false>(f, hook, std::move(effect));
	}

	template <typename Fn>
	void useEffect(Fn effect, const std::vector<detail::EffectDependency>& deps)
	{
		auto& f = detail::currentFrame();
		std::uint32_t hook = f.NextHook++;

		auto& slot = f.Store->GetEffectSlot(f.Component, hook);
		if (detail::depsChanged(slot, deps))
		{
			detail::pushEffect<false>(f, hook, std::move(effect));
		}
	}

	template <typename Fn> void useLayoutEffect(Fn effect)
	{
		auto& f = detail::currentFrame();
		std::uint32_t hook = f.NextHook++;

		detail::pushEffect<true>(f, hook, std::move(effect));
	}

	template <typename Fn>
	void useLayoutEffect(
		Fn effect,
		const std::vector<detail::EffectDependency>& deps
	)
	{
		auto& f = detail::currentFrame();
		std::uint32_t hook = f.NextHook++;

		auto& slot = f.Store->GetEffectSlot(f.Component, hook);
		if (detail::depsChanged(slot, deps))
		{
			detail::pushEffect<true>(f, hook, std::move(effect));
		}
	}

	template <typename T>
	auto useMemo(
		std::function<T()> cb,
		const std::vector<detail::EffectDependency>& deps
	) -> const T&
	{
		auto& f = detail::currentFrame();
		std::uint32_t hook = f.NextHook++;

		detail::MemoSlot& slot = f.Store->GetMemoSlot(f.Component, hook);
		if (detail::depsChanged(slot, deps))
		{
			slot.Value = cb();
			slot.HasRun = true;
		}

		return std::any_cast<const T&>(slot.Value);
	}

	template <typename Fn>
	auto useCallback(Fn fn, const std::vector<detail::EffectDependency>& deps)
		-> const Fn&
	{
		return useMemo<Fn>(
			std::function<Fn()>{[fn] -> auto { return fn; }},
			deps
		);
	}

	template <typename T>
	auto useAnimation(T target, const AnimationOptions& opts)
		-> std::pair<T&, AnimationControl<T>>
	{
		auto& f = detail::currentFrame();
		std::uint32_t hook = f.NextHook++;

		detail::HookStore* store = f.Store;
		detail::NodeId id = f.Component;

		anim::AnimatedValue<T>& a = store->GetOrCreate<anim::AnimatedValue<T>>(
			id,
			hook,
			anim::AnimatedValue<T>{}
		);

		bool reducedMotion = Application::main != nullptr &&
							 Application::main->ReducedMotion() &&
							 !opts.ForceMotion;
		bool snapped = false;

		if (!a.Initialized)
		{
			a.Jump(target);
			a.Duration = opts.Duration;
			a.Easing = opts.Curve;
		}
		else if (a.Target != target)
		{
			if (reducedMotion)
			{
				a.Jump(target);
				a.Duration = opts.Duration;
				a.Easing = opts.Curve;
				a.EasingFunction = nullptr;
				a.Options.Delay = opts.Delay;
				a.Options.Repeat = opts.Repeat;
				a.Options.RepeatType = opts.RepeatType;
				a.Options.RepeatDelay = opts.RepeatDelay;
				snapped = true;
			}
			else
			{
				a.StartWithOptions(
					target,
					opts.Duration,
					opts.Curve,
					opts.Delay,
					opts.Repeat,
					opts.RepeatType,
					opts.RepeatDelay
				);
			}
		}
		else
		{
			a.Duration = opts.Duration;
			a.Easing = opts.Curve;
			a.EasingFunction = nullptr;
			a.Options.Delay = opts.Delay;
			a.Options.Repeat = opts.Repeat;
			a.Options.RepeatType = opts.RepeatType;
			a.Options.RepeatDelay = opts.RepeatDelay;
			if (reducedMotion && a.Active)
			{
				a.Jump(target);
				a.Duration = opts.Duration;
				a.Easing = opts.Curve;
				snapped = true;
			}
		}

		if (a.Active && !reducedMotion)
		{
			store->PushAnimation(
				id,
				hook,
				[store, id, hook, opts](double dt) -> bool
				{
					bool active = false;
					bool completed = false;

					store->Mutate<anim::AnimatedValue<T>>(
						id,
						hook,
						[&](anim::AnimatedValue<T>& s) -> auto
						{
							s.Duration = opts.Duration;
							if (s.EasingFunction == nullptr)
							{
								s.Easing = opts.Curve;
							}
							bool wasActive = s.Active;
							s.Advance(static_cast<float>(dt));
							completed = wasActive && !s.Active;
							active = s.Active;
						}
					);

					if (completed && opts.OnComplete)
					{
						opts.OnComplete();
					}
					return active;
				}
			);
		}

		if (snapped && opts.OnComplete)
		{
			auto complete = opts.OnComplete;
			store->PushAnimation(
				id,
				hook,
				[complete = std::move(complete)](double) -> bool
				{
					complete();
					return false;
				}
			);
		}

		return {a.Value, AnimationControl<T>{store, id, hook}};
	}

	template <typename T>
	auto useAnimation(
		T target,
		anim::Curve curve = anim::presets::springs::Smooth,
		float duration = 0.2F
	) -> std::pair<T&, AnimationControl<T>>
	{
		AnimationOptions opts;
		opts.Curve = curve;
		opts.Duration = duration;
		return useAnimation(std::move(target), opts);
	}

	template <typename T>
	auto useKeyframes(anim::Track<T> track)
		-> std::pair<T&, AnimationControl<T>>
	{
		auto& f = detail::currentFrame();
		std::uint32_t hook = f.NextHook++;

		detail::HookStore* store = f.Store;
		detail::NodeId id = f.Component;

		detail::KeyframesSlot<T>& slot =
			store->GetOrCreate<detail::KeyframesSlot<T>>(
				id,
				hook,
				detail::KeyframesSlot<T>{}
			);

		bool reducedMotion = Application::main != nullptr &&
							 Application::main->ReducedMotion();

		if (!slot.Initialized)
		{
			slot.State = std::move(track);
			if (reducedMotion)
			{
				if (!slot.State.Keyframes.empty())
				{
					slot.State.Jump(slot.State.Keyframes.back());
				}
				else
				{
					slot.State.Stop();
				}
			}
			else if (!slot.State.Active && slot.State.Keyframes.size() >= 2)
			{
				slot.State.Start(slot.State.Keyframes.front());
			}
			slot.Initialized = true;
		}
		else if (reducedMotion && slot.State.Active)
		{
			if (!slot.State.Keyframes.empty())
			{
				slot.State.Jump(slot.State.Keyframes.back());
			}
			else
			{
				slot.State.Stop();
			}
		}

		if (slot.State.Active && !reducedMotion)
		{
			store->PushAnimation(
				id,
				hook,
				[store, id, hook](double dt) -> bool
				{
					bool active = false;
					store->Mutate<detail::KeyframesSlot<T>>(
						id,
						hook,
						[&](detail::KeyframesSlot<T>& s) -> auto
						{
							s.State.Advance(static_cast<float>(dt));
							active = s.State.Active;
						}
					);
					return active;
				}
			);
		}

		return {slot.State.Value, AnimationControl<T>{store, id, hook, true}};
	}

	template <typename T>
	auto useAnimation(T target, anim::EasingFn easing, float duration = 0.2F)
		-> std::pair<T&, AnimationControl<T>>
	{
		auto& f = detail::currentFrame();
		std::uint32_t hook = f.NextHook++;

		anim::AnimatedValue<T>& a =
			f.Store->GetOrCreate<anim::AnimatedValue<T>>(
				f.Component,
				hook,
				anim::AnimatedValue<T>{}
			);

		bool reducedMotion = Application::main != nullptr &&
							 Application::main->ReducedMotion();

		if (!a.Initialized)
		{
			a.Jump(target);
			a.Duration = duration;
			a.EasingFunction = easing;
		}
		else if (a.Target != target)
		{
			if (reducedMotion)
			{
				a.Jump(target);
				a.Duration = duration;
				a.EasingFunction = easing;
			}
			else
			{
				a.Start(target, duration, easing);
			}
		}
		else
		{
			a.Duration = duration;
			a.EasingFunction = easing;
			if (reducedMotion && a.Active)
			{
				a.Jump(target);
				a.Duration = duration;
				a.EasingFunction = easing;
			}
		}

		detail::HookStore* store = f.Store;
		detail::NodeId id = f.Component;

		if (a.Active && !reducedMotion)
		{
			store->PushAnimation(
				id,
				hook,
				[store, id, hook, duration, easing](double dt) -> bool
				{
					bool active = false;

					store->Mutate<anim::AnimatedValue<T>>(
						id,
						hook,
						[&](anim::AnimatedValue<T>& s) -> auto
						{
							s.Duration = duration;
							if (s.EasingFunction != nullptr)
							{
								s.EasingFunction = easing;
							}
							s.Advance(static_cast<float>(dt));
							active = s.Active;
						}
					);
					return active;
				}
			);
		}

		return {a.Value, AnimationControl<T>{store, id, hook}};
	}

	struct SheetRule
	{
		std::string_view Selector;
		styles::StyleList Declarations;
	};

	struct SheetScopeOptions
	{
		std::uint32_t Depth = 3;
	};

	auto useStyleSheet(
		std::initializer_list<SheetRule> rules,
		const std::vector<::mocca::detail::EffectDependency>& deps = {},
		SheetScopeOptions options = {}
	) -> styles::SheetScope;
}
