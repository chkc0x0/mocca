#pragma once
#include "ComponentName.h"
#include "core/Api.h"
#include "core/Element.h"
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <utility>

namespace mocca::widgets
{
	struct ComponentKey
	{
	public:
		constexpr ComponentKey() = default;
		constexpr explicit ComponentKey(std::uint64_t value) : Value(value)
		{
		}

		constexpr explicit operator std::uint64_t() const
		{
			return Value;
		}

		auto operator<=>(const ComponentKey& other) const = default;

		[[nodiscard]] constexpr auto Empty() const -> bool
		{
			return Value == 0;
		}

		std::uint64_t Value = 0;
	};

	template <class T> inline auto componentKey() -> ComponentKey
	{
		static const ComponentKey Key{
			mocca::detail::hashString(mocca::detail::className<T>()),
		};
		return Key;
	}

	template <class D>
	concept ComponentType = requires {
		typename D::ComponentProps;
		{ D::DefaultRenderer() } -> std::convertible_to<ComponentPropsFn>;
	};

	template <class Fn, class P>
	concept ComponentRenderFn =
		std::invocable<Fn&, const P&> &&
		std::convertible_to<std::invoke_result_t<Fn&, const P&>, Element>;

	class mc_api ComponentRegistry
	{
	public:
		static auto Push() -> void;
		static auto Pop() -> bool;
		[[nodiscard]] static auto Depth() -> std::size_t;

		[[nodiscard]] static auto Count() -> std::size_t;

		template <class D, class Fn>
			requires ComponentType<D> &&
					 ComponentRenderFn<Fn, typename D::ComponentProps>
		static auto Replace(Fn fn) -> void
		{
			Replace(
				componentKey<D>(),
				mocca::detail::bindProps<typename D::ComponentProps>(
					std::move(fn)
				)
			);
		}

		template <class D, class Fn>
			requires ComponentType<D> &&
					 ComponentRenderFn<Fn, typename D::ComponentProps>
		static auto Replace(const D& /*component*/, Fn fn) -> void
		{
			Replace<D>(std::move(fn));
		}

		template <class D>
			requires ComponentType<D>
		static auto Restore() -> bool
		{
			return Restore(componentKey<D>());
		}

		template <class D>
			requires ComponentType<D>
		static auto Restore(const D& /*component*/) -> bool
		{
			return Restore<D>();
		}

		template <class D>
			requires ComponentType<D>
		[[nodiscard]] static auto IsReplaced() -> bool
		{
			return IsReplaced(componentKey<D>());
		}

		template <class D>
			requires ComponentType<D>
		[[nodiscard]] static auto IsReplaced(const D& /*component*/) -> bool
		{
			return IsReplaced<D>();
		}

		static auto Replace(ComponentKey key, ComponentPropsFn fn) -> void;
		static auto Restore(ComponentKey key) -> bool;
		static auto Reset() -> void;

		[[nodiscard]] static auto IsReplaced(ComponentKey key) -> bool;

		template <class D>
			requires ComponentType<D>
		static auto Renderer() -> ComponentPropsFn
		{
			return Resolve(componentKey<D>(), D::DefaultRenderer());
		}

		[[nodiscard]] static auto Resolve(
			ComponentKey key,
			ComponentPropsFn fallback
		) -> ComponentPropsFn;

		[[nodiscard]] static auto Generation() -> std::uint64_t;

		class Scope
		{
		public:
			Scope()
			{
				Push();
			}

			Scope(const Scope&) = delete;
			auto operator=(const Scope&) -> Scope& = delete;

			~Scope()
			{
				Pop();
			}
		};
	};
}
