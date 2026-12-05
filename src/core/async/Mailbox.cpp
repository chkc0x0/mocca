#include "core/async/Mailbox.h"
#include "core/Logger.h"
#include "utils/ThreadGuard.h"
#include <deque>
#include <mutex>
#include <utility>
#include <vector>

namespace mocca::async
{
	struct Rejection
	{
		Rejection(
			std::shared_ptr<std::atomic<bool>> handled,
			std::string message
		)
			: Handled(std::move(handled)), Message(std::move(message))
		{
		}

		std::shared_ptr<std::atomic<bool>> Handled;
		std::string Message;
	};

	struct Queues
	{
		std::mutex Mutex;
		std::deque<std::function<void()>> Mailbox;
		std::deque<std::function<void()>> Microtasks;
		std::vector<Rejection> Rejections;
		std::function<void()> Wake;
	};

	auto queues() -> Queues&
	{
		static auto* instance = new Queues();
		return *instance;
	}

	void wake(bool fromOffThread)
	{
		if (!fromOffThread)
		{
			return;
		}

		std::function<void()> handler;
		{
			auto& q = queues();
			std::scoped_lock lock{q.Mutex};
			handler = q.Wake;
		}

		if (handler != nullptr)
		{
			handler();
		}
	}

	void flushRejections()
	{
		std::vector<Rejection> pending;
		{
			auto& q = queues();
			std::scoped_lock lock{q.Mutex};
			pending = std::move(q.Rejections);
			q.Rejections.clear();
		}

		for (const auto& rejection : pending)
		{
			if (rejection.Handled->load(std::memory_order_relaxed))
			{
				continue;
			}

			mc_error(
				ErrorCode::UserSide,
				"unhandled promise rejection: {}",
				rejection.Message
			);
		}
	}

	void postToMain(std::function<void()> fn)
	{
		if (fn == nullptr)
		{
			return;
		}

		bool offThread = !mocca::detail::ThreadGuard::IsUiThread();
		{
			auto& q = queues();
			std::scoped_lock lock{q.Mutex};
			q.Mailbox.push_back(std::move(fn));
		}

		wake(offThread);
	}

	void queueMicrotask(std::function<void()> fn)
	{
		if (fn == nullptr)
		{
			return;
		}

		bool offThread = !mocca::detail::ThreadGuard::IsUiThread();
		{
			auto& q = queues();
			std::scoped_lock lock{q.Mutex};
			q.Microtasks.push_back(std::move(fn));
		}

		wake(offThread);
	}

	auto drainMainThread(std::size_t cap) -> bool
	{
		mc_assertUiThread("PostToMain drain");

		static thread_local bool draining = false;
		if (draining)
		{
			return true;
		}

		draining = true;
		std::size_t ran = 0;
		bool more = false;

		for (;;)
		{
			std::function<void()> task;
			{
				auto& q = queues();
				std::scoped_lock lock{q.Mutex};

				auto& source = q.Mailbox.empty() ? q.Microtasks : q.Mailbox;
				if (source.empty())
				{
					break;
				}

				if (ran >= cap)
				{
					more = true;
					break;
				}

				task = std::move(source.front());
				source.pop_front();
			}

			ran++;
			task();
		}

		draining = false;
		flushRejections();
		return more;
	}

	namespace detail
	{
		void setWakeHandler(std::function<void()> handler)
		{
			auto& q = queues();
			std::scoped_lock lock{q.Mutex};
			q.Wake = std::move(handler);
		}

		void noteRejection(
			std::shared_ptr<std::atomic<bool>> handled,
			std::string message
		)
		{
			if (handled == nullptr)
			{
				return;
			}

			auto& q = queues();
			std::scoped_lock lock{q.Mutex};
			q.Rejections.emplace_back(std::move(handled), std::move(message));
		}
	}
}
