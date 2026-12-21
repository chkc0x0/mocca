#pragma once
#include "Easing.h"
#include "Timeline.h"
#include <algorithm>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace mocca::anim
{
	class Subscription
	{
	public:
		Subscription() = default;

		explicit Subscription(std::function<void()> cancel)
			: _cancel(std::move(cancel))
		{
		}

		~Subscription()
		{
			Cancel();
		}

		Subscription(const Subscription&) = delete;
		auto operator=(const Subscription&) -> Subscription& = delete;

		Subscription(Subscription&& other) noexcept
			: _cancel(std::move(other._cancel))
		{
		}

		auto operator=(Subscription&& other) noexcept -> Subscription&
		{
			if (this != &other)
			{
				Cancel();
				_cancel = std::move(other._cancel);
			}
			return *this;
		}

		void Cancel()
		{
			if (_cancel)
			{
				auto cancel = std::move(_cancel);
				cancel();
			}
		}

		[[nodiscard]] auto Valid() const -> bool
		{
			return static_cast<bool>(_cancel);
		}

	private:
		std::function<void()> _cancel;
	};

	template <typename T> auto valueEquals(const T& a, const T& b) -> bool
	{
		if constexpr (requires { a == b; })
		{
			return static_cast<bool>(a == b);
		}
		else
		{
			return false;
		}
	}

	template <typename T> struct ValueState
	{
	public:
		T Value{};
		std::vector<std::pair<std::uint64_t, std::function<void(const T&)>>>
			Subscribers;
		std::uint64_t NextSubscription = 1;
		std::function<void()> Dirty;
		std::function<bool()> IsRenderingThis;
		bool RenderRead = false;
		std::function<void(std::function<bool(double)>)> PushAnimation;
		std::optional<Track<T>> Animation;
		bool AnimationActive = false;
	};

	template <typename T>
	auto notifyValue(ValueState<T>& state, const T& value) -> void
	{
		auto subscribers = state.Subscribers;
		for (auto& [id, fn] : subscribers)
		{
			(void)id;
			if (fn)
			{
				fn(value);
			}
		}
		if (state.RenderRead && state.Dirty)
		{
			state.Dirty();
		}
	}

	template <typename T> class MotionValue
	{
	public:
		MotionValue() = default;

		explicit MotionValue(std::shared_ptr<ValueState<T>> state)
			: _state(std::move(state))
		{
		}

		[[nodiscard]] auto Valid() const -> bool
		{
			return _state != nullptr;
		}

		[[nodiscard]] auto State() const -> std::shared_ptr<ValueState<T>>
		{
			return _state;
		}

		[[nodiscard]] auto Get() const -> const T&
		{
			static const T Fallback{};
			if (!_state)
			{
				return Fallback;
			}
			if (_state->IsRenderingThis && _state->IsRenderingThis())
			{
				_state->RenderRead = true;
			}
			return _state->Value;
		}

		auto Set(const T& value) const -> void
		{
			if (!_state)
			{
				return;
			}
			if (valueEquals(_state->Value, value))
			{
				return;
			}
			_state->Value = value;
			notifyValue(*_state, _state->Value);
		}

		auto AnimateTo(
			const T& target,
			Easing easing = Easing{},
			float duration = 0.2F,
			RecordOptions opts = {}
		) const -> void
		{
			if (!_state)
			{
				return;
			}

			std::shared_ptr<ValueState<T>> state = _state;

			Track<T> track;
			track.Keyframes = {state->Value, target};
			track.Duration = duration;
			opts.Easing = std::move(easing);
			track.Options = std::move(opts);
			track.Start(state->Value);

			state->Animation = std::move(track);
			state->AnimationActive = true;

			auto push = state->PushAnimation;
			if (!push)
			{
				return;
			}

			std::weak_ptr<ValueState<T>> weak = state;
			push(
				[weak](double dt) -> bool
				{
					auto s = weak.lock();
					if (!s || !s->AnimationActive || !s->Animation.has_value())
					{
						return false;
					}

					s->Animation->Advance(static_cast<float>(dt));
					T next = s->Animation->Value;
					bool active = s->Animation->Active;
					if (!valueEquals(s->Value, next))
					{
						s->Value = next;
						notifyValue(*s, s->Value);
					}
					if (!active)
					{
						s->AnimationActive = false;
						s->Animation.reset();
					}
					return active;
				}
			);
		}

		auto Stop() const -> void
		{
			if (!_state)
			{
				return;
			}
			_state->AnimationActive = false;
			_state->Animation.reset();
		}

		[[nodiscard]] auto OnChange(std::function<void(const T&)> fn) const
			-> Subscription
		{
			if (!_state)
			{
				return {};
			}

			std::uint64_t id = _state->NextSubscription++;
			_state->Subscribers.push_back({id, std::move(fn)});

			std::weak_ptr<ValueState<T>> weak = _state;
			return Subscription(
				[weak, id]() -> void
				{
					if (auto state = weak.lock())
					{
						std::erase_if(
							state->Subscribers,
							[id](const auto& entry) -> bool
							{ return entry.first == id; }
						);
					}
				}
			);
		}

	private:
		std::shared_ptr<ValueState<T>> _state;
	};
}
