#pragma once
#include "core/async/Promise.h"
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

namespace mocca::async
{
	struct PoolOptions
	{
		std::size_t MinThreads = 1;
		std::size_t MaxThreads = 0;
		std::chrono::milliseconds IdleTimeout{5000};
	};

	class ThreadPool
	{
	public:
		enum class Lane : uint8_t
		{
			Frame,
			Background,
		};

		ThreadPool();
		explicit ThreadPool(std::size_t threads);

		explicit ThreadPool(PoolOptions options);
		~ThreadPool();

		ThreadPool(const ThreadPool&) = delete;
		auto operator=(const ThreadPool&) -> ThreadPool& = delete;

		template <class F>
		auto Submit(F&& f)
			-> Promise<std::invoke_result_t<F, const CancelToken&>>
		{
			return Submit(Lane::Background, std::forward<F>(f));
		}

		template <class F>
		auto Submit(Lane lane, F&& f)
			-> Promise<std::invoke_result_t<F, const CancelToken&>>
		{
			using R = std::invoke_result_t<F, const CancelToken&>;

			auto body = std::make_shared<std::decay_t<F>>(std::forward<F>(f));
			auto* self = this;

			return Promise<R>::New(
				[body, lane, self](
					Promise<R>::Resolve resolve,
					Promise<R>::Reject reject,
					const CancelToken& token
				) -> void
				{
					self->_enqueue(
						lane,
						[body, resolve, reject, token]() mutable -> void
						{
							if (token.Cancelled())
							{
								return;
							}

							try
							{
								if constexpr (std::is_void_v<R>)
								{
									(*body)(token);
									resolve();
								}
								else
								{
									resolve((*body)(token));
								}
							}
							catch (...)
							{
								reject(std::current_exception());
							}
						}
					);
				}
			);
		}

		[[nodiscard]] auto Size() const -> std::size_t;
		[[nodiscard]] auto Max() const -> std::size_t;
		[[nodiscard]] auto Queued() const -> std::size_t;
		[[nodiscard]] auto Running() const -> std::size_t;
		[[nodiscard]] auto Inline() const -> bool;

	private:
		struct Worker
		{
			std::atomic<bool> Finished{false};
			std::jthread Thread;
		};

		void _enqueue(Lane lane, std::function<void()> job);
		void _workerLoop(Worker* self);
		void _spawnLocked();
		void _reapLocked(std::vector<std::shared_ptr<Worker>>& retired);
		[[nodiscard]] auto _liveLocked() const -> std::size_t;

		mutable std::mutex _mutex;
		std::condition_variable _cv;
		std::deque<std::function<void()>> _frame;
		std::deque<std::function<void()>> _background;
		std::vector<std::shared_ptr<Worker>> _workers;
		std::chrono::milliseconds _idleTimeout{1000};
		std::size_t _min = 0;
		std::size_t _max = 0;
		std::size_t _running = 0;
		bool _stop = false;
	};
}
