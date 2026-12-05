#include "utils/ThreadGuard.h"
#include "core/Logger.h"
#include <atomic>
#include <thread>

namespace mocca::detail
{
	namespace
	{
		std::atomic<std::thread::id> uiThread{};
		std::atomic<bool> isBound{false};
		std::atomic<bool> isFatal{true};
		std::atomic<uint64_t> violationCount{0};
	}

	void ThreadGuard::Bind()
	{
		uiThread.store(std::this_thread::get_id(), std::memory_order_release);
		isBound.store(true, std::memory_order_release);
	}

	void ThreadGuard::Unbind()
	{
		isBound.store(false, std::memory_order_release);
	}

	auto ThreadGuard::IsUiThread() -> bool
	{
		if (!isBound.load(std::memory_order_acquire))
		{
			return true;
		}

		return uiThread.load(std::memory_order_acquire) ==
			   std::this_thread::get_id();
	}

	auto ThreadGuard::Bound() -> bool
	{
		return isBound.load(std::memory_order_acquire);
	}

	void ThreadGuard::Violation(const char* what)
	{
		violationCount.fetch_add(1, std::memory_order_relaxed);

		if (isFatal.load(std::memory_order_relaxed))
		{
			mc_assert(false, "{} was touched from non main thread", what);
			return;
		}

		mc_error(
			ErrorCode::UserSide,
			"{} was touched from non main thread",
			what
		);
	}

	void ThreadGuard::SetFatal(bool fatal)
	{
		isFatal.store(fatal, std::memory_order_relaxed);
	}

	auto ThreadGuard::Fatal() -> bool
	{
		return isFatal.load(std::memory_order_relaxed);
	}

	auto ThreadGuard::Violations() -> uint64_t
	{
		return violationCount.load(std::memory_order_relaxed);
	}

	void ThreadGuard::ResetViolations()
	{
		violationCount.store(0, std::memory_order_relaxed);
	}
}
