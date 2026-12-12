#include "utils/Metrics.h"

namespace mocca::detail
{
	auto Metrics::Counters()
		-> std::array<Metrics::StageCounters,
					  static_cast<size_t>(Metrics::Stage::Count)>&
	{
		static std::array<Metrics::StageCounters,
						  static_cast<size_t>(Metrics::Stage::Count)>
			counters;
		return counters;
	}
}
