#pragma once
#include <atomic>
#include <cstddef>
#include <functional>
#include <memory>
#include <string>

namespace mocca::async
{
	void postToMain(std::function<void()> fn);
	void queueMicrotask(std::function<void()> fn);
	auto drainMainThread(std::size_t cap = 4096) -> bool;

	namespace detail
	{
		void setWakeHandler(std::function<void()> handler);

		void noteRejection(
			std::shared_ptr<std::atomic<bool>> handled,
			std::string message
		);
	}
}
