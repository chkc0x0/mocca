#pragma once
#include "core/async/Promise.h"
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <stdexcept>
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

	namespace detail
	{
		template <class R, class Job>
		auto forward(
			const Job& job,
			typename Promise<R>::Resolve resolve,
			typename Promise<R>::Reject reject
		) -> void
		{
			auto onError = [reject](std::exception_ptr e) -> void
			{ reject(e); };

			if constexpr (std::is_void_v<R>)
			{
				auto onValue = [resolve]() -> void { resolve(); };
				job.Then(onValue).Catch(onError);
			}
			else
			{
				auto onValue = [resolve](R value) -> void
				{ resolve(std::move(value)); };
				job.Then(onValue).Catch(onError);
			}
		}
	}

	class ThreadPool;

	auto defaultPool() -> ThreadPool*;

	struct DeferredInterval
	{
		mocca::TimerId Id = 0;
		CancelToken Token;

		auto Cancel() -> bool
		{
			Token.Cancel();
			return mocca::clearTimer(Id);
		}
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

		void WaitIdle();

		[[nodiscard]] auto Size() const -> std::size_t;
		[[nodiscard]] auto Max() const -> std::size_t;
		[[nodiscard]] auto Queued() const -> std::size_t;
		[[nodiscard]] auto Running() const -> std::size_t;
		[[nodiscard]] auto Inline() const -> bool;

		template <class F>
		auto Defer(
			double ms,
			F&& f
		) -> Promise<std::invoke_result_t<std::decay_t<F>, const CancelToken&>>
		{
			using R = std::invoke_result_t<std::decay_t<F>, const CancelToken&>;

			auto body = std::make_shared<std::decay_t<F>>(std::forward<F>(f));
			auto* self = this;

			return Promise<R>::New(
				[ms, body, self](
					Promise<R>::Resolve resolve,
					Promise<R>::Reject reject,
					const CancelToken& token
				) -> void
				{
					struct Slot
					{
						mocca::TimerId Id = 0;
						bool Dead = false;
					};

					CancelToken owned = token;
					auto slot = std::make_shared<Slot>();

					slot->Id = mocca::setTimeout(
						ms,
						[slot, body, self, owned, resolve, reject]() -> void
						{
							if (slot->Dead)
							{
								return;
							}

							auto job = self->Submit(
								[body, owned](const CancelToken&) -> R
								{ return (*body)(owned); }
							);

							detail::forward<R>(job, resolve, reject);
						}
					);

					owned.OnCancel(
						[slot]() -> void
						{
							slot->Dead = true;
							mocca::clearTimer(slot->Id);
						}
					);
				}
			);
		}

		auto DeferInterval(
			double ms,
			std::function<bool(const CancelToken&)> fn
		) -> DeferredInterval;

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
		std::condition_variable _idle;
		std::deque<std::function<void()>> _frame;
		std::deque<std::function<void()>> _background;
		std::vector<std::shared_ptr<Worker>> _workers;
		std::chrono::milliseconds _idleTimeout{1000};
		std::size_t _min = 0;
		std::size_t _max = 0;
		std::size_t _running = 0;
		bool _stop = false;
	};

	template <class F>
	auto setTimeoutBg(double ms, F&& f)
		-> Promise<std::invoke_result_t<std::decay_t<F>, const CancelToken&>>
	{
		using R = std::invoke_result_t<std::decay_t<F>, const CancelToken&>;

		auto* pool = defaultPool();
		if (pool == nullptr)
		{
			return Promise<R>::Rejected(
				std::make_exception_ptr(
					std::runtime_error("no application to defer work on")
				)
			);
		}

		return pool->Defer(ms, std::forward<F>(f));
	}

	inline auto setIntervalBg(
		double ms,
		std::function<bool(const CancelToken&)> fn
	) -> DeferredInterval
	{
		auto* pool = defaultPool();
		if (pool == nullptr)
		{
			return {};
		}

		return pool->DeferInterval(ms, std::move(fn));
	}
}
