#pragma once
#include "Identifiers.h"
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

namespace mocca
{
	namespace detail
	{
		inline auto nextContextTypeId() -> std::uint64_t
		{
			static std::uint64_t counter = 0;
			return ++counter;
		}

		template <class T> auto contextTypeId() -> std::uint64_t
		{
			static std::uint64_t id = nextContextTypeId();
			return id;
		}

		template <class T> auto contextTypeToken() -> const void*
		{
			static int token = 0;
			return &token;
		}

		inline auto contextKeyId(
			std::string_view name,
			std::uint64_t typeId
		) -> std::uint64_t
		{
			auto seed = static_cast<std::size_t>(hashString(name));
			hashCombine(seed, static_cast<std::size_t>(typeId));
			return static_cast<std::uint64_t>(seed);
		}
	}
	
	template <class T> class ContextKey
	{
	public:
		ContextKey(std::string_view name, T fallback)
			: _name(name), _fallback(std::move(fallback)),
			  _id(detail::contextKeyId(name, detail::contextTypeId<T>()))
		{
		}

		[[nodiscard]] auto Name() const -> std::string_view
		{
			return _name;
		}

		[[nodiscard]] auto Fallback() const -> const T&
		{
			return _fallback;
		}

		[[nodiscard]] auto Id() const -> std::uint64_t
		{
			return _id;
		}

	private:
		std::string _name;
		T _fallback;
		std::uint64_t _id;
	};
}
