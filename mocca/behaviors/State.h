#pragma once
#include "core/Hooks.h"
#include "core/Logger.h"
#include "input/InputTypes.h"
#include <concepts>
#include <cstdint>
#include <functional>
#include <optional>
#include <string_view>
#include <utility>

namespace mocca::behaviors
{
	enum class ChangeSource : uint8_t
	{
		Programmatic,
		Pointer,
		Keyboard,
		Text,
		AssistiveTechnology,
		Virtual,
		Agent,
	};

	enum class ChangeReason : uint8_t
	{
		Programmatic,
		Imperative,
		Press,
		Toggle,
		Select,
		Keyboard,
		Typeahead,
		Escape,
		OutsidePress,
		Trigger,
		Timeout,
		Drag,
		Focus,
	};

	constexpr auto changeReasonToString(ChangeReason reason) -> std::string_view
	{
		switch (reason)
		{
		case ChangeReason::Programmatic:
			return "programmatic";
		case ChangeReason::Imperative:
			return "imperative";
		case ChangeReason::Press:
			return "press";
		case ChangeReason::Toggle:
			return "toggle";
		case ChangeReason::Select:
			return "select";
		case ChangeReason::Keyboard:
			return "keyboard";
		case ChangeReason::Typeahead:
			return "typeahead";
		case ChangeReason::Escape:
			return "escape-key";
		case ChangeReason::OutsidePress:
			return "outside-press";
		case ChangeReason::Trigger:
			return "trigger-press";
		case ChangeReason::Timeout:
			return "timeout";
		case ChangeReason::Drag:
			return "drag";
		case ChangeReason::Focus:
			return "focus";
		}

		return "unknown";
	}

	struct ChangeDetails
	{
		ChangeReason Reason{ChangeReason::Programmatic};
		ChangeSource Source = ChangeSource::Programmatic;
		bool Canceled = false;

		void Cancel()
		{
			Canceled = true;
		}
	};

	[[nodiscard]] auto isReasonDismissal(ChangeReason reason) -> bool;
	[[nodiscard]] auto changeSourceOf(InputSource source) -> ChangeSource;

	template <class T> auto changeEquals(const T& a, const T& b) -> bool
	{
		if constexpr (requires {
						  { a == b } -> std::convertible_to<bool>;
					  })
		{
			return a == b;
		}
		else
		{
			return false;
		}
	}

	namespace detail
	{
		template <class T> struct ControllableSetter
		{
			StateSetter<T> Internal;

			std::function<bool(const T&)> IsCurrent;
			std::function<const T&()> ReadCurrent;
			bool Controlled = false;
			std::function<void(const T&, ChangeDetails&)> OnChange;

			auto Set(T next, ChangeDetails& details) const -> bool
			{
				if (IsCurrent && IsCurrent(next))
				{
					return false;
				}

				if (OnChange)
				{
					OnChange(next, details);
				}

				if (details.Canceled)
				{
					return false;
				}

				if (!Controlled)
				{
					Internal(std::move(next));
				}

				return true;
			}
		};
	}

	template <class T> struct ControllableStateOptions
	{
		std::optional<T> Value;
		T DefaultValue{};
		std::function<void(const T&, ChangeDetails&)> OnChange;
	};

	template <class T> class ControllableState
	{
	public:
		ControllableState(
			const T& value,
			bool controlled,
			detail::ControllableSetter<T> setter
		)
			: _value(value), _controlled(controlled), _setter(std::move(setter))
		{
		}

		[[nodiscard]] auto Value() const -> const T&
		{
			return _value;
		}

		[[nodiscard]] auto Current() const -> const T&
		{
			return _setter.ReadCurrent();
		}

		[[nodiscard]] auto Controlled() const -> bool
		{
			return _controlled;
		}

		auto Set(T next) const -> bool
		{
			ChangeDetails details{};
			return _setter.Set(std::move(next), details);
		}

		auto Set(T next, ChangeDetails& details) const -> bool
		{
			return _setter.Set(std::move(next), details);
		}

		auto Update(const std::function<T(const T&)>& updater) const -> bool
		{
			ChangeDetails details{};
			return Update(updater, details);
		}

		auto Update(
			const std::function<T(const T&)>& updater,
			ChangeDetails& details
		) const -> bool
		{
			T next = updater(_setter.ReadCurrent());
			return _setter.Set(std::move(next), details);
		}

	private:
		T _value;
		bool _controlled;
		detail::ControllableSetter<T> _setter;
	};

	template <class T>
	auto useControllableState(ControllableStateOptions<T> opts)
		-> ControllableState<T>
	{
		auto [state, setState] = useState<T>(std::move(opts.DefaultValue));

		bool controlled = opts.Value.has_value();
		auto previous = useRef<bool>(controlled);
		if (previous.Current != controlled)
		{
			mc_warning(
				"useControllableState: a value switched between controlled and "
				"uncontrolled; keep it one or the other for its lifetime"
			);
			previous.Current = controlled;
		}

		const T& current = controlled ? *opts.Value : state;

		std::function<bool(const T&)> isCurrent;
		std::function<const T&()> readCurrent;
		if (controlled)
		{
			readCurrent = [snapshot = current]() -> const T&
			{ return snapshot; };
			isCurrent = [readCurrent](const T& next) -> bool
			{ return changeEquals(readCurrent(), next); };
		}
		else
		{
			readCurrent = [setState]() -> const T&
			{ return setState.Current(); };
			isCurrent = [readCurrent](const T& next) -> bool
			{ return changeEquals(readCurrent(), next); };
		}

		return ControllableState<T>{
			current,
			controlled,
			detail::ControllableSetter<T>{
				.Internal = setState,
				.IsCurrent = std::move(isCurrent),
				.ReadCurrent = std::move(readCurrent),
				.Controlled = controlled,
				.OnChange = std::move(opts.OnChange),
			},
		};
	}
}
