#include "core/async/ThreadPool.h"
#include "core/Application.h"
#include "core/Logger.h"
#include <algorithm>
#include <atomic>

namespace mocca::async
{
	auto defaultPool() -> ThreadPool*
	{
		if (Application::main == nullptr)
		{
			return nullptr;
		}

		return &Application::main->Concurrency();
	}

	auto ThreadPool::DeferInterval(
		double ms,
		std::function<bool(const CancelToken&)> fn
	) -> DeferredInterval
	{
		if (fn == nullptr)
		{
			return {};
		}

		struct State
		{
			std::atomic<bool> Busy{false};
			std::atomic<bool> Stop{false};
			CancelToken Token;
			mocca::TimerId Id = 0;
		};

		auto state = std::make_shared<State>();
		auto* self = this;

		state->Id = mocca::setInterval(
			ms,
			[state, self, fn = std::move(fn)]() -> void
			{
				if (state->Stop.load(std::memory_order_relaxed) ||
					state->Token.Cancelled())
				{
					return;
				}

				if (state->Busy.exchange(true))
				{
					return;
				}

				auto job = self->Submit(
					[state, fn](const CancelToken&) -> bool
					{
						if (state->Stop.load(std::memory_order_relaxed))
						{
							return false;
						}

						bool keep = fn(state->Token);
						if (!keep)
						{
							state->Stop.store(true, std::memory_order_relaxed);
						}

						return keep;
					}
				);

				job.Then(
					   [state](bool keep) -> void
					   {
						   state->Busy = false;

						   if (!keep)
						   {
							   state->Token.Cancel();
							   mocca::clearTimer(state->Id);
						   }
					   }
				)
					.Catch(
						[state](std::exception_ptr error) -> void
						{
							state->Busy = false;
							state->Stop.store(true, std::memory_order_relaxed);
							state->Token.Cancel();
							mocca::clearTimer(state->Id);

							mc_error(
								ErrorCode::UserSide,
								"background interval body threw, interval "
								"stopped: {}",
								detail::describe(error)
							);
						}
					);
			}
		);

		return {.Id = state->Id, .Token = state->Token};
	}

	ThreadPool::ThreadPool() : ThreadPool(PoolOptions{})
	{
	}

	ThreadPool::ThreadPool(std::size_t threads)
		: ThreadPool(PoolOptions{.MinThreads = threads, .MaxThreads = threads})
	{
	}

	ThreadPool::ThreadPool(PoolOptions options)
	{
		_min = options.MinThreads;
		_max = options.MaxThreads;
		_idleTimeout = options.IdleTimeout;

		if (_max == 0 && _min > 0)
		{
			_max = std::max<std::size_t>({
				_min,
				static_cast<unsigned long>(1),
				std::thread::hardware_concurrency() - 1,
			});
		}

		_max = std::max(_max, _min);

		if (_max == 0)
		{
			_min = 0;
			return;
		}

		std::scoped_lock lock{_mutex};
		for (std::size_t i = 0; i < _min; ++i)
		{
			_spawnLocked();
		}
	}

	ThreadPool::~ThreadPool()
	{
		{
			std::scoped_lock lock{_mutex};
			_stop = true;
		}

		_cv.notify_all();

		std::vector<std::shared_ptr<Worker>> workers;
		{
			std::scoped_lock lock{_mutex};
			workers.swap(_workers);
		}

		for (auto& worker : workers)
		{
			if (worker->Thread.joinable())
			{
				worker->Thread.join();
			}
		}
	}

	void ThreadPool::WaitIdle()
	{
		std::unique_lock lock{_mutex};
		_idle.wait(
			lock,
			[this]() -> bool
			{ return _running == 0 && _frame.empty() && _background.empty(); }
		);
	}

	auto ThreadPool::Size() const -> std::size_t
	{
		std::scoped_lock lock{_mutex};
		return _liveLocked();
	}

	auto ThreadPool::Max() const -> std::size_t
	{
		return _max;
	}

	auto ThreadPool::Queued() const -> std::size_t
	{
		std::scoped_lock lock{_mutex};
		return _frame.size() + _background.size();
	}

	auto ThreadPool::Running() const -> std::size_t
	{
		std::scoped_lock lock{_mutex};
		return _running;
	}

	auto ThreadPool::Inline() const -> bool
	{
		return _max == 0;
	}

	auto ThreadPool::_liveLocked() const -> std::size_t
	{
		return static_cast<std::size_t>(std::count_if(
			_workers.begin(),
			_workers.end(),
			[](const std::shared_ptr<Worker>& worker) -> bool
			{ return !worker->Finished.load(std::memory_order_relaxed); }
		));
	}

	void ThreadPool::_spawnLocked()
	{
		auto worker = std::make_shared<Worker>();
		_workers.push_back(worker);

		worker->Thread = std::jthread(
			[this, self = worker.get()]() -> void { _workerLoop(self); }
		);
	}

	void ThreadPool::_reapLocked(std::vector<std::shared_ptr<Worker>>& retired)
	{
		std::erase_if(
			_workers,
			[&retired](const std::shared_ptr<Worker>& worker) -> bool
			{
				if (!worker->Finished.load(std::memory_order_relaxed))
				{
					return false;
				}

				retired.push_back(worker);
				return true;
			}
		);
	}

	void ThreadPool::_enqueue(Lane lane, std::function<void()> job)
	{
		if (Inline())
		{
			job();
			return;
		}

		std::vector<std::shared_ptr<Worker>> retired;
		bool runHere = false;

		{
			std::scoped_lock lock{_mutex};

			if (_stop)
			{
				runHere = true;
			}
			else
			{
				auto& queue = lane == Lane::Frame ? _frame : _background;
				queue.push_back(std::move(job));

				_reapLocked(retired);

				auto live = _liveLocked();
				auto outstanding = _running + _frame.size() +
								   _background.size();

				if (live < _max && outstanding > live)
				{
					_spawnLocked();
				}
			}
		}

		retired.clear();

		if (runHere)
		{
			job();
			return;
		}

		_cv.notify_all();
	}

	void ThreadPool::_workerLoop(Worker* self)
	{
		auto hasWork = [this]() -> bool
		{ return _stop || !_frame.empty() || !_background.empty(); };

		for (;;)
		{
			std::function<void()> job;

			{
				std::unique_lock lock{_mutex};

				bool retired = false;

				if (_liveLocked() > _min)
				{
					bool woken = _cv.wait_for(lock, _idleTimeout, hasWork);

					if (!woken && _liveLocked() > _min)
					{
						self->Finished.store(true, std::memory_order_relaxed);
						retired = true;
					}
				}
				else
				{
					_cv.wait(lock, hasWork);
				}

				if (retired)
				{
					return;
				}

				if (_frame.empty() && _background.empty())
				{
					if (_stop)
					{
						return;
					}

					continue;
				}

				auto& queue = _frame.empty() ? _background : _frame;
				job = std::move(queue.front());
				queue.pop_front();
				_running++;
			}

			try
			{
				job();
			}
			catch (std::exception& e)
			{
				mc_error(
					ErrorCode::InvalidState,
					"job threw exception: {}",
					e.what()
				);
			}

			{
				std::scoped_lock lock{_mutex};
				_running--;
			}

			_idle.notify_all();
		}
	}
}
