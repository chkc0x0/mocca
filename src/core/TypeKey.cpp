#include "core/TypeKey.h"
#include <mutex>
#include <string>
#include <unordered_map>

namespace mocca::detail
{
	struct Registry
	{
		std::mutex Mutex;
		std::unordered_map<std::string, std::uint64_t> Entries;
		std::uint64_t Next = 0;
	};

	auto registry() -> Registry&
	{
		static Registry instance;
		return instance;
	}

	auto internTypeId(std::string_view key) -> std::uint64_t
	{
		auto& reg = registry();
		std::scoped_lock lock{reg.Mutex};

		auto it = reg.Entries.find(std::string(key));
		if (it == reg.Entries.end())
		{
			it = reg.Entries.emplace(std::string(key), ++reg.Next).first;
		}
		return it->second;
	}

	auto internTypeToken(std::string_view key) -> const void*
	{
		auto& reg = registry();
		std::scoped_lock lock{reg.Mutex};

		auto it = reg.Entries.find(std::string(key));
		if (it == reg.Entries.end())
		{
			it = reg.Entries.emplace(std::string(key), ++reg.Next).first;
		}
		return static_cast<const void*>(&it->second);
	}
}
