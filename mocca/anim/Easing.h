#pragma once
#include "Curve.h"
#include <functional>
#include <type_traits>
#include <utility>

namespace mocca::anim
{
	using EasingFn = std::function<float(float)>;

	class Easing
	{
	public:
		Easing() = default;

		Easing(const Curve& curve) : _curve(curve)
		{
		}

		Easing(Curve&& curve) : _curve(curve)
		{
		}

		Easing(EasingFn fn) : _fn(std::move(fn))
		{
		}

		template <typename Fn>
			requires(
				!std::is_same_v<std::decay_t<Fn>, Easing> &&
				!std::is_same_v<std::decay_t<Fn>, EasingFn> &&
				!std::is_same_v<std::decay_t<Fn>, Curve> &&
				requires(Fn& f, float x) { static_cast<float>(f(x)); }
			)
		Easing(Fn&& fn) : _fn(std::forward<Fn>(fn))
		{
		}

		[[nodiscard]] auto IsFunction() const -> bool
		{
			return static_cast<bool>(_fn);
		}

		[[nodiscard]] auto IsSpring() const -> bool
		{
			return !_fn && _curve.Kind == CurveKind::Spring;
		}

		[[nodiscard]] auto CurveValue() const -> const Curve&
		{
			return _curve;
		}

		[[nodiscard]] auto Sample(float x) const -> float
		{
			return _fn ? _fn(x) : sample(_curve, x);
		}

	private:
		Curve _curve{};
		EasingFn _fn;
	};
}
