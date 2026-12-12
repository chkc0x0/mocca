#pragma once
#include "core/Api.h"
#include <cstdint>
#include <string_view>

namespace mocca::detail
{
	template <class T> auto typeKey() -> std::string_view
	{
#ifdef _MSC_VER
		static const std::string_view Key = __FUNCSIG__;
#else
		static const std::string_view Key = __PRETTY_FUNCTION__;
#endif
		return Key;
	}

	[[nodiscard]] mc_api auto internTypeId(std::string_view key)
		-> std::uint64_t;
	[[nodiscard]] mc_api auto internTypeToken(std::string_view key) -> const
		void*;
}
