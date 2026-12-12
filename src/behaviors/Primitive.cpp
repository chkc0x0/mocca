#include "behaviors/Primitive.h"
#include <atomic>

namespace mocca::behaviors::detail
{
	auto nextPrimitiveId() -> PrimitiveId
	{
		static std::atomic<PrimitiveId> counter{0};
		return counter.fetch_add(1, std::memory_order_relaxed) + 1;
	}
}
