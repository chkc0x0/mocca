#pragma once
#include "CancelToken.h"
#include "Mailbox.h"
#include "core/Timer.h"
#include <atomic>
#include <cstddef>
#include <exception>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace mocca
{
	template <class T> class Promise;

	namespace detail
	{
		template <class T>
		using PromiseStored =
			std::conditional_t<std::is_void_v<T>, std::monostate, T>;

		template <class P> struct IsPromise : std::false_type
		{
		};

		template <class U> struct IsPromise<Promise<U>> : std::true_type
		{
		};

		template <class F, class T, bool IsVoid = std::is_void_v<T>>
		struct ThenResult
		{
			using Type = std::invoke_result_t<F, T>;
		};

		template <class F, class T> struct ThenResult<F, T, true>
		{
			using Type = std::invoke_result_t<F>;
		};

		template <class F, class T>
		using PromiseThenResult = ThenResult<F, T>::Type;

		template <class T, bool IsVoid = std::is_void_v<T>>
		struct ResolveSignature
		{
			using Type = void(T);
		};

		template <class T> struct ResolveSignature<T, true>
		{
			using Type = void();
		};

		template <class T>
		struct PromiseState : std::enable_shared_from_this<PromiseState<T>>
		{
			using Self = std::shared_ptr<PromiseState<T>>;
			using Continuation = std::function<void(const Self&)>;

			mutable std::mutex Mutex;
			std::optional<PromiseStored<T>> Value;
			std::exception_ptr Error;
			bool Settled = false;
			std::vector<Continuation> Continuations;
			std::shared_ptr<std::atomic<bool>> Handled =
				std::make_shared<std::atomic<bool>>(false);
			async::CancelToken Token;

			auto Fulfil(PromiseStored<T> value) -> void
			{
				_complete(
					[this, &value]() -> void
					{ Value.emplace(std::move(value)); },
					nullptr
				);
			}

			auto Reject(std::exception_ptr error) -> void
			{
				_complete([]() -> void {}, std::move(error));
			}

		private:
			auto _complete(
				const std::function<void()>& store,
				std::exception_ptr error
			) -> void
			{
				std::vector<Continuation> continuations;
				std::string rejection;
				bool report = false;

				{
					std::scoped_lock lock{Mutex};
					if (Settled)
					{
						return;
					}

					Settled = true;
					Error = std::move(error);
					store();
					continuations = std::move(Continuations);
					Continuations.clear();

					report = Error != nullptr &&
							 !Handled->load(std::memory_order_relaxed) &&
							 !async::detail::isCancelledError(Error);

					if (report)
					{
						rejection = async::detail::describe(Error);
					}
				}

				if (report)
				{
					async::detail::noteRejection(Handled, rejection);
				}

				if (!continuations.empty())
				{
					Self self = this->shared_from_this();
					for (auto& continuation : continuations)
					{
						async::queueMicrotask(
							[self,
							 c = std::move(continuation)]() mutable -> void
							{ c(self); }
						);
					}
				}
			}
		};
	}

	template <class T> struct Settled
	{
		std::optional<T> Value;
		std::exception_ptr Error;

		[[nodiscard]] auto Ok() const -> bool
		{
			return Error == nullptr;
		}
	};

	template <class T> class Promise
	{
	public:
		using ValueType = T;
		using State = detail::PromiseState<T>;
		using Self = std::shared_ptr<State>;
		using Stored = detail::PromiseStored<T>;
		using Resolve =
			std::function<typename detail::ResolveSignature<T>::Type>;
		using Reject = std::function<void(std::exception_ptr)>;
		using Body =
			std::function<void(Resolve, Reject, const async::CancelToken&)>;

		Promise() = default;

		explicit Promise(std::shared_ptr<State> state)
			: _state(std::move(state))
		{
		}

		static auto New(const Body& body) -> Promise<T>
		{
			auto state = std::make_shared<State>();
			Invoke(state, std::move(body));
			return Promise<T>{state};
		}

		static auto New(async::CancelToken external, Body body) -> Promise<T>
		{
			auto state = std::make_shared<State>();
			state->Token.Link(std::move(external));
			Invoke(state, std::move(body));
			return Promise<T>{state};
		}

		static auto Resolved(Stored value) -> Promise<T>
		{
			auto state = std::make_shared<State>();
			state->Fulfil(std::move(value));
			return Promise<T>{state};
		}

		static auto Rejected(std::exception_ptr error) -> Promise<T>
		{
			auto state = std::make_shared<State>();
			state->Reject(std::move(error));
			return Promise<T>{state};
		}

		[[nodiscard]] auto Pending() const -> bool
		{
			if (_state == nullptr)
			{
				return false;
			}

			std::lock_guard lock{_state->Mutex};
			return !_state->Settled;
		}

		[[nodiscard]] auto Same(const Promise& other) const -> bool
		{
			return _state == other._state;
		}

		[[nodiscard]] auto TryValue() const -> const Stored*
		{
			if (_state == nullptr)
			{
				return nullptr;
			}

			std::lock_guard lock{_state->Mutex};
			return _state->Value ? &*_state->Value : nullptr;
		}

		[[nodiscard]] auto Error() const -> std::exception_ptr
		{
			if (_state == nullptr)
			{
				return nullptr;
			}

			std::lock_guard lock{_state->Mutex};
			return _state->Error;
		}

		void Cancel()
		{
			if (_state == nullptr)
			{
				return;
			}

			_state->Token.Cancel();
			_state->Reject(std::make_exception_ptr(async::CancelledError{}));
		}

		template <class F> auto Then(F f) const
		{
			using Raw = detail::PromiseThenResult<F, T>;

			if constexpr (detail::IsPromise<Raw>::value)
			{
				return _flatten<typename Raw::ValueType>(std::move(f));
			}
			else
			{
				return _chain<Raw>(std::move(f));
			}
		}

		template <class F> auto Catch(F f) const -> Promise<T>
		{
			using Raw = std::invoke_result_t<F, std::exception_ptr>;

			auto parent = _state;
			auto child = std::make_shared<State>();
			parent->Handled->store(true, std::memory_order_relaxed);

			auto continuation =
				[child, f = std::move(f)](const Self& parent) mutable -> void
			{
				if (parent->Error == nullptr)
				{
					child->Fulfil(*parent->Value);
					return;
				}

				try
				{
					if constexpr (detail::IsPromise<Raw>::value)
					{
						Bridge(f(parent->Error), child);
					}
					else if constexpr (std::is_void_v<Raw>)
					{
						f(parent->Error);

						if constexpr (std::is_void_v<T>)
						{
							child->Fulfil({});
						}
					}
					else
					{
						child->Fulfil(f(parent->Error));
					}
				}
				catch (...)
				{
					child->Reject(std::current_exception());
				}
			};

			Attach(parent, std::move(continuation));
			return Promise<T>{child};
		}

		auto Finally(std::function<void()> f) const -> Promise<T>
		{
			auto parent = _state;
			auto child = std::make_shared<State>();
			parent->Handled->store(true, std::memory_order_relaxed);

			auto continuation =
				[child, f = std::move(f)](const Self& parent) mutable -> void
			{
				try
				{
					if (f != nullptr)
					{
						f();
					}
				}
				catch (...)
				{
					child->Reject(std::current_exception());
					return;
				}

				if (parent->Error != nullptr)
				{
					child->Reject(parent->Error);
				}
				else
				{
					child->Fulfil(*parent->Value);
				}
			};

			Attach(parent, std::move(continuation));
			return Promise<T>{child};
		}

		static auto All(std::span<const Promise> ps) -> Promise<std::vector<T>>
		{
			static_assert(!std::is_void_v<T>, "All() needs a value type");

			auto out = std::make_shared<detail::PromiseState<std::vector<T>>>();
			if (ps.empty())
			{
				out->Fulfil({});
				return Promise<std::vector<T>>{out};
			}

			struct Join
			{
				std::vector<T> Values;
				std::size_t Remaining = 0;
				std::shared_ptr<detail::PromiseState<std::vector<T>>> Out;
			};

			auto join = std::make_shared<Join>();
			join->Values.resize(ps.size());
			join->Remaining = ps.size();
			join->Out = out;

			for (std::size_t i = 0; i < ps.size(); ++i)
			{
				auto state = ps[i]._state;
				state->Handled->store(true, std::memory_order_relaxed);

				auto continuation = [join, i](const Self& state) -> void
				{
					if (state->Error != nullptr)
					{
						join->Out->Reject(state->Error);
						return;
					}

					join->Values[i] = *state->Value;
					if (--join->Remaining == 0)
					{
						join->Out->Fulfil(std::move(join->Values));
					}
				};

				Attach(state, std::move(continuation));
			}

			return Promise<std::vector<T>>{out};
		}

		static auto AllSettled(std::span<const Promise> ps)
			-> Promise<std::vector<Settled<T>>>
		{
			static_assert(
				!std::is_void_v<T>,
				"AllSettled() needs a value type"
			);
			using Results = std::vector<Settled<T>>;

			auto out = std::make_shared<detail::PromiseState<Results>>();
			if (ps.empty())
			{
				out->Fulfil({});
				return Promise<Results>{out};
			}

			struct Join
			{
				Results Values;
				std::size_t Remaining = 0;
				std::shared_ptr<detail::PromiseState<Results>> Out;
			};

			auto join = std::make_shared<Join>();
			join->Values.resize(ps.size());
			join->Remaining = ps.size();
			join->Out = out;

			for (std::size_t i = 0; i < ps.size(); ++i)
			{
				auto state = ps[i]._state;
				state->Handled->store(true, std::memory_order_relaxed);

				auto continuation = [join, i](const Self& state) -> void
				{
					auto& slot = join->Values[i];
					if (state->Error == nullptr)
					{
						slot.Value = *state->Value;
					}
					else
					{
						slot.Error = state->Error;
					}

					if (--join->Remaining == 0)
					{
						join->Out->Fulfil(std::move(join->Values));
					}
				};

				Attach(state, std::move(continuation));
			}

			return Promise<Results>{out};
		}

		static auto Race(std::span<const Promise> ps) -> Promise<T>
		{
			auto out = std::make_shared<State>();
			for (const auto& p : ps)
			{
				auto state = p._state;
				state->Handled->store(true, std::memory_order_relaxed);

				auto continuation = [out](const Self& state) -> void
				{
					if (state->Error != nullptr)
					{
						out->Reject(state->Error);
					}
					else
					{
						out->Fulfil(*state->Value);
					}
				};

				Attach(state, std::move(continuation));
			}

			return Promise<T>{out};
		}

		static auto Any(std::span<const Promise> ps) -> Promise<T>
		{
			auto out = std::make_shared<State>();
			auto remaining = std::make_shared<std::size_t>(ps.size());

			if (ps.empty())
			{
				out->Reject(
					std::make_exception_ptr(
						std::runtime_error("Promise::Any of an empty set")
					)
				);
				return Promise<T>{out};
			}

			for (const auto& p : ps)
			{
				auto state = p._state;
				state->Handled->store(true, std::memory_order_relaxed);

				auto continuation = [out, remaining](const Self& state) -> void
				{
					if (state->Error == nullptr)
					{
						out->Fulfil(*state->Value);
						return;
					}

					if (--*remaining == 0)
					{
						out->Reject(state->Error);
					}
				};

				Attach(state, std::move(continuation));
			}

			return Promise<T>{out};
		}

		static auto Timeout(Promise<T> p, double ms) -> Promise<T>
		{
			auto out = std::make_shared<State>();
			auto settled = std::make_shared<std::atomic<bool>>(false);
			auto timer = std::make_shared<TimerId>(0);

			*timer = mocca::setTimeout(
				ms,
				[settled, out]() -> void
				{
					if (settled->exchange(true))
					{
						return;
					}

					out->Reject(std::make_exception_ptr(async::TimeoutError{}));
				}
			);

			auto state = p._state;
			state->Handled->store(true, std::memory_order_relaxed);

			Attach(
				state,
				[out, settled, timer](const Self& state) -> void
				{
					if (settled->exchange(true))
					{
						return;
					}

					mocca::clearTimer(*timer);

					if (state->Error != nullptr)
					{
						out->Reject(state->Error);
					}
					else
					{
						out->Fulfil(*state->Value);
					}
				}
			);

			return Promise<T>{out};
		}

	private:
		template <class> friend class Promise;

		static auto
		Invoke(const std::shared_ptr<State>& state, const Body& body) -> void
		{
			if (body == nullptr)
			{
				state->Reject(
					std::make_exception_ptr(
						std::runtime_error("promise body is null")
					)
				);
				return;
			}

			auto reject = [state](std::exception_ptr e) -> void
			{ state->Reject(std::move(e)); };

			try
			{
				body(MakeResolve(state), reject, state->Token);
			}
			catch (...)
			{
				state->Reject(std::current_exception());
			}
		}

		static auto MakeResolve(const std::shared_ptr<State>& state) -> Resolve
		{
			if constexpr (std::is_void_v<T>)
			{
				return Resolve{[state]() -> void { state->Fulfil({}); }};
			}
			else
			{
				return Resolve{
					[state](T value) -> void
					{ state->Fulfil(std::move(value)); },
				};
			}
		}

		static auto Attach(
			const std::shared_ptr<State>& state,
			State::Continuation continuation
		) -> void
		{
			{
				std::lock_guard lock{state->Mutex};
				if (!state->Settled)
				{
					state->Continuations.push_back(std::move(continuation));
					return;
				}
			}

			async::queueMicrotask(
				[state, c = std::move(continuation)]() mutable -> void
				{ c(state); }
			);
		}

		template <class U, class F> auto _chain(F f) const -> Promise<U>
		{
			auto parent = _state;
			auto child = std::make_shared<detail::PromiseState<U>>();
			parent->Handled->store(true, std::memory_order_relaxed);

			auto continuation =
				[child, f = std::move(f)](const Self& parent) mutable -> void
			{
				if (parent->Error != nullptr)
				{
					child->Reject(parent->Error);
					return;
				}

				try
				{
					if constexpr (std::is_void_v<T>)
					{
						if constexpr (std::is_void_v<U>)
						{
							f();
							child->Fulfil({});
						}
						else
						{
							child->Fulfil(f());
						}
					}
					else
					{
						if constexpr (std::is_void_v<U>)
						{
							f(*parent->Value);
							child->Fulfil({});
						}
						else
						{
							child->Fulfil(f(*parent->Value));
						}
					}
				}
				catch (...)
				{
					child->Reject(std::current_exception());
				}
			};

			Attach(parent, std::move(continuation));
			return Promise<U>{child};
		}

		template <class U, class F> auto _flatten(F f) const -> Promise<U>
		{
			auto parent = _state;
			auto child = std::make_shared<detail::PromiseState<U>>();
			parent->Handled->store(true, std::memory_order_relaxed);

			auto continuation =
				[child, f = std::move(f)](const Self& parent) mutable -> void
			{
				if (parent->Error != nullptr)
				{
					child->Reject(parent->Error);
					return;
				}

				try
				{
					if constexpr (std::is_void_v<T>)
					{
						Bridge(f(), child);
					}
					else
					{
						Bridge(f(*parent->Value), child);
					}
				}
				catch (...)
				{
					child->Reject(std::current_exception());
				}
			};

			Attach(parent, std::move(continuation));
			return Promise<U>{child};
		}

		template <class U>
		static auto Bridge(
			const Promise<U>& inner,
			const std::shared_ptr<detail::PromiseState<U>>& child
		) -> void
		{
			Attach(
				inner._state,
				[child](const std::shared_ptr<detail::PromiseState<U>>& state)
					-> void
				{
					if (state->Error != nullptr)
					{
						child->Reject(state->Error);
					}
					else
					{
						child->Fulfil(*state->Value);
					}
				}
			);
		}

		std::shared_ptr<State> _state;
	};

	namespace async
	{
		inline auto sleep(double ms) -> Promise<void>
		{
			struct Slot
			{
				TimerId Id = 0;
				bool Dead = false;
			};

			return Promise<void>::New(
				[ms](
					const Promise<void>::Resolve& resolve,
					const Promise<void>::Reject&,
					const async::CancelToken& token
				) -> void
				{
					async::CancelToken self = token;
					auto slot = std::make_shared<Slot>();
					slot->Id = mocca::setTimeout(
						ms,
						[resolve, slot]() -> void
						{
							if (!slot->Dead)
							{
								resolve();
							}
						}
					);

					self.OnCancel(
						[slot]() -> void
						{
							slot->Dead = true;
							mocca::clearTimer(slot->Id);
						}
					);
				}
			);
		}

		template <class T> auto timeout(Promise<T> p, double ms) -> Promise<T>
		{
			return Promise<T>::Timeout(std::move(p), ms);
		}
	}
}
