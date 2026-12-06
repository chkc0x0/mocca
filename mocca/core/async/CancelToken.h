#pragma once
#include <exception>
#include <functional>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <utility>
#include <vector>

namespace mocca::async
{
	class CancelledError : public std::runtime_error
	{
	public:
		CancelledError() : std::runtime_error("promise cancelled")
		{
		}
	};

	class TimeoutError : public std::runtime_error
	{
	public:
		TimeoutError() : std::runtime_error("promise timed out")
		{
		}
	};

	class CancelToken
	{
	public:
		CancelToken() : _state(std::make_shared<State>())
		{
		}

		[[nodiscard]] auto Cancelled() const -> bool
		{
			if (_state == nullptr)
			{
				return false;
			}

			std::scoped_lock lock{_state->Mutex};
			return _state->IsCancelled;
		}

		auto OnCancel(std::function<void()> cb) -> void
		{
			if (cb == nullptr)
			{
				return;
			}

			bool fire = false;
			{
				std::scoped_lock lock{_state->Mutex};
				if (_state->IsCancelled)
				{
					fire = true;
				}
				else
				{
					_state->Callbacks.push_back(std::move(cb));
				}
			}

			if (fire)
			{
				cb();
			}
		}

		auto Link(CancelToken other) -> void
		{
			if (other._state == _state)
			{
				return;
			}

			other.OnCancel([self = *this]() mutable -> void { self.Cancel(); });
		}

		void Cancel()
		{
			std::vector<std::function<void()>> callbacks;
			{
				std::scoped_lock lock{_state->Mutex};
				if (_state->IsCancelled)
				{
					return;
				}

				_state->IsCancelled = true;
				callbacks = std::move(_state->Callbacks);
				_state->Callbacks.clear();
			}

			for (auto& cb : callbacks)
			{
				cb();
			}
		}

	private:
		struct State
		{
			std::mutex Mutex;
			bool IsCancelled = false;
			std::vector<std::function<void()>> Callbacks;
		};

		std::shared_ptr<State> _state;
	};

	namespace detail
	{
		inline auto isCancelledError(const std::exception_ptr& error) -> bool
		{
			if (error == nullptr)
			{
				return false;
			}

			try
			{
				std::rethrow_exception(error);
			}
			catch (const CancelledError&)
			{
				return true;
			}
			catch (...)
			{
				return false;
			}
		}

		inline auto describe(const std::exception_ptr& error) -> std::string
		{
			if (error == nullptr)
			{
				return "unknown";
			}

			try
			{
				std::rethrow_exception(error);
			}
			catch (const std::exception& ex)
			{
				return ex.what();
			}
			catch (...)
			{
				return "unknown exception";
			}
		}
	}
}
