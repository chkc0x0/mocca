#include "core/InView.h"
#include <deque>
#include <mutex>

namespace mocca
{
	auto internInViewConfig(const InViewConfig& config) -> const InViewConfig*
	{
		thread_local const InViewConfig* last = nullptr;
		if (last != nullptr && *last == config)
		{
			return last;
		}

		static std::mutex mutex;
		static std::deque<InViewConfig> configs;

		std::scoped_lock lock(mutex);
		for (const auto& existing : configs)
		{
			if (existing == config)
			{
				last = &existing;
				return last;
			}
		}

		configs.push_back(config);
		last = &configs.back();
		return last;
	}
}
