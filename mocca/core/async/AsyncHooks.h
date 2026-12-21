#pragma once
#include "core/Hooks.h"
#include "core/HookStore.h"
#include "core/Timer.h"
#include "core/async/Promise.h"
#include <cstdint>
#include <exception>
#include <functional>
#include <memory>
#include <optional>
#include <type_traits>
#include <utility>
#include <vector>

namespace mocca
{
	namespace detail
	{
		enum class AsyncPhase : std::uint8_t
		{
			Loading,
			Ready,
			Error,
		};

		template <typename R> struct AwaitValue
		{
			using Type = R;
		};

		template <typename U> struct AwaitValue<Promise<U>>
		{
			using Type = U;
		};

		template <typename T> struct AsyncCell
		{
			AsyncPhase Phase = AsyncPhase::Loading;
			PromiseStored<T> Value{};
			std::exception_ptr Error;

			std::optional<Promise<T>> Inflight;

			std::optional<Promise<T>> Source;

			std::vector<EffectDependency> LastDeps;
			bool HasRun = false;
			bool Dead = false;
			std::uint64_t Epoch = 0;
		};

		inline auto notifyAsync(HookStore& store, NodeId id) -> void
		{
			store.Touch(id);
		}

		template <typename T>
		auto settleReady(
			HookStore& store,
			NodeId id,
			const std::shared_ptr<AsyncCell<T>>& cell,
			std::uint64_t epoch,
			PromiseStored<T> value
		) -> void
		{
			if (cell == nullptr || cell->Dead || cell->Epoch != epoch)
			{
				return;
			}

			cell->Phase = AsyncPhase::Ready;
			cell->Value = std::move(value);
			cell->Error = nullptr;
			cell->Inflight.reset();
			notifyAsync(store, id);
		}

		template <typename T>
		auto settleError(
			HookStore& store,
			NodeId id,
			const std::shared_ptr<AsyncCell<T>>& cell,
			std::uint64_t epoch,
			std::exception_ptr error
		) -> void
		{
			if (cell == nullptr || cell->Dead || cell->Epoch != epoch)
			{
				return;
			}

			cell->Phase = AsyncPhase::Error;
			cell->Error = std::move(error);
			cell->Inflight.reset();
			notifyAsync(store, id);
		}

		template <typename T>
		auto watch(
			HookStore& store,
			NodeId id,
			const std::shared_ptr<AsyncCell<T>>& cell,
			const Promise<T>& promise,
			std::uint64_t epoch
		) -> void
		{
			HookStore* s = &store;

			if constexpr (std::is_void_v<T>)
			{
				promise
					.Then(
						[s, id, cell, epoch]() -> void
						{ settleReady<T>(*s, id, cell, epoch, {}); }
					)
					.Catch(
						[s, id, cell, epoch](std::exception_ptr e) -> void
						{ settleError<T>(*s, id, cell, epoch, std::move(e)); }
					);
			}
			else
			{
				promise
					.Then(
						[s, id, cell, epoch](T value) -> void
						{
							settleReady<T>(
								*s,
								id,
								cell,
								epoch,
								std::move(value)
							);
						}
					)
					.Catch(
						[s, id, cell, epoch](std::exception_ptr e) -> void
						{ settleError<T>(*s, id, cell, epoch, std::move(e)); }
					);
			}
		}

		template <typename T>
		auto restart(
			HookStore& store,
			NodeId id,
			const std::shared_ptr<AsyncCell<T>>& cell,
			Promise<T> promise
		) -> void
		{
			if (cell->Inflight)
			{
				cell->Inflight->Cancel();
				cell->Inflight.reset();
			}

			cell->Phase = AsyncPhase::Loading;
			cell->Value = PromiseStored<T>{};
			cell->Error = nullptr;

			std::uint64_t epoch = ++cell->Epoch;
			cell->Inflight = promise;
			watch<T>(store, id, cell, promise, epoch);
		}

		template <typename T, typename Factory>
		auto invokeFactory(Factory&& factory) -> Promise<T>
		{
			using Raw = std::invoke_result_t<Factory&&>;

			try
			{
				if constexpr (IsPromise<Raw>::value)
				{
					return factory();
				}
				else if constexpr (std::is_void_v<T>)
				{
					factory();
					return Promise<void>::Resolved({});
				}
				else
				{
					return Promise<T>::Resolved(factory());
				}
			}
			catch (...)
			{
				return Promise<T>::Rejected(std::current_exception());
			}
		}

		template <typename T> struct AsyncSlot
		{
			using Cell = AsyncCell<T>;

			std::shared_ptr<Cell> Current;
			bool Dead = false;
		};

		struct TimerHookSlot
		{
			double Ms = 0.0;
			TimerId Timer = 0;
			bool Armed = false;
			bool Dead = false;
			std::function<void()> Fn;
		};

		struct TransitionSlot
		{
			bool Pending = false;
			bool Dead = false;
			TimerId Timer = 0;
		};
	}

	template <typename T> struct AsyncState
	{
		using Stored = detail::PromiseStored<T>;

		detail::AsyncPhase Phase = detail::AsyncPhase::Loading;
		Stored Value{};
		std::exception_ptr Error;

		[[nodiscard]] auto Loading() const -> bool
		{
			return Phase == detail::AsyncPhase::Loading;
		}

		[[nodiscard]] auto Ready() const -> bool
		{
			return Phase == detail::AsyncPhase::Ready;
		}

		[[nodiscard]] auto Failed() const -> bool
		{
			return Phase == detail::AsyncPhase::Error;
		}

		[[nodiscard]] auto operator->() const -> const Stored*
		{
			return std::addressof(Value);
		}

		[[nodiscard]] auto operator*() const -> const Stored&
		{
			return Value;
		}
	};

	namespace detail
	{
		template <typename T>
		auto snapshot(const AsyncCell<T>& cell) -> AsyncState<T>
		{
			AsyncState<T> out;
			out.Phase = cell.Phase;
			out.Value = cell.Value;
			out.Error = cell.Error;
			return out;
		}

		template <typename T>
		auto cellFor(HookStore& store, NodeId id, std::uint32_t hook)
			-> std::shared_ptr<AsyncCell<T>>
		{
			using Cell = AsyncCell<T>;
			using Slot = std::shared_ptr<Cell>;

			Slot& slot = store.GetOrCreate<Slot>(id, hook, Slot{});
			if (slot == nullptr)
			{
				slot = std::make_shared<Cell>();
				Slot cell = slot;
				std::function<void()> cancel = [cell]() -> void
				{
					cell->Dead = true;
					if (cell->Inflight)
					{
						cell->Inflight->Cancel();
						cell->Inflight.reset();
					}
				};

				store.PushUnmount(id, cancel);

				store.PushReviver(
					id,
					[&store, id, cell, cancel]() -> void
					{
						if (!cell->Dead)
						{
							return;
						}

						cell->Dead = false;
						cell->HasRun = false;
						cell->Phase = AsyncPhase::Loading;
						cell->Value = PromiseStored<T>{};
						cell->Error = nullptr;
						cell->Inflight.reset();
						cell->Epoch++;

						store.PushUnmount(id, cancel);
					}
				);
			}

			return slot;
		}
	}

	template <typename Factory>
	auto useAsync(Factory factory) -> AsyncState<
		typename detail::AwaitValue<std::invoke_result_t<Factory&>>::Type>
	{
		using T = detail::AwaitValue<std::invoke_result_t<Factory&>>::Type;

		auto& f = detail::currentFrame();
		std::uint32_t hook = f.NextHook++;
		detail::HookStore& store = *f.Store;
		detail::NodeId id = f.Component;

		auto cell = detail::cellFor<T>(store, id, hook);

		if (!cell->HasRun)
		{
			cell->HasRun = true;
			detail::restart<T>(
				store,
				id,
				cell,
				detail::invokeFactory<T>(factory)
			);
		}

		return detail::snapshot<T>(*cell);
	}

	template <typename Factory>
	auto
	useAsync(Factory factory, const std::vector<detail::EffectDependency>& deps)
		-> AsyncState<
			typename detail::AwaitValue<std::invoke_result_t<Factory&>>::Type>
	{
		using T = detail::AwaitValue<std::invoke_result_t<Factory&>>::Type;

		auto& f = detail::currentFrame();
		std::uint32_t hook = f.NextHook++;
		detail::HookStore& store = *f.Store;
		detail::NodeId id = f.Component;

		auto cell = detail::cellFor<T>(store, id, hook);

		if (detail::depsChanged(*cell, deps))
		{
			cell->HasRun = true;
			detail::restart<T>(
				store,
				id,
				cell,
				detail::invokeFactory<T>(factory)
			);
		}

		return detail::snapshot<T>(*cell);
	}

	template <typename T>
	auto usePromise(const Promise<T>& promise) -> AsyncState<T>
	{
		auto& f = detail::currentFrame();
		std::uint32_t hook = f.NextHook++;
		detail::HookStore& store = *f.Store;
		detail::NodeId id = f.Component;

		auto cell = detail::cellFor<T>(store, id, hook);

		bool same = cell->Source.has_value() && cell->Source->Same(promise);
		if (!cell->HasRun || !same)
		{
			cell->HasRun = true;
			cell->Source = promise;
			cell->Phase = detail::AsyncPhase::Loading;
			cell->Value = detail::PromiseStored<T>{};
			cell->Error = nullptr;

			std::uint64_t epoch = ++cell->Epoch;
			detail::watch<T>(store, id, cell, promise, epoch);
		}

		return detail::snapshot<T>(*cell);
	}

	template <typename Key, typename T> struct ResourceCache
	{
		struct Entry
		{
			std::shared_ptr<detail::AsyncCell<T>> Cell;
			std::uint64_t LastUse = 0;
		};

		std::optional<Key> Current;
		std::unordered_map<Key, Entry> Entries;
		std::uint64_t Clock = 0;
		std::size_t Capacity = 16;
		bool Dead = false;
	};

	template <typename Key, typename Loader>
	auto useResource(const Key& key, Loader loader)
		-> AsyncState<typename detail::AwaitValue<
			std::invoke_result_t<Loader&, const Key&>>::Type>
	{
		using T =
			detail::AwaitValue<std::invoke_result_t<Loader&, const Key&>>::Type;
		using Cache = ResourceCache<Key, T>;
		using Slot = std::shared_ptr<Cache>;

		auto& f = detail::currentFrame();
		std::uint32_t hook = f.NextHook++;
		detail::HookStore& store = *f.Store;
		detail::NodeId id = f.Component;

		Slot& slot = store.GetOrCreate<Slot>(id, hook, Slot{});
		if (slot == nullptr)
		{
			slot = std::make_shared<Cache>();
			Slot cache = slot;
			store.PushUnmount(
				id,
				[cache]() -> void
				{
					cache->Dead = true;
					for (auto& [k, entry] : cache->Entries)
					{
						entry.Cell->Dead = true;
						if (entry.Cell->Inflight)
						{
							entry.Cell->Inflight->Cancel();
							entry.Cell->Inflight.reset();
						}
					}
					cache->Entries.clear();
				}
			);
		}

		Cache& cache = *slot;
		cache.Current = key;

		auto it = cache.Entries.find(key);
		if (it == cache.Entries.end())
		{
			auto cell = std::make_shared<detail::AsyncCell<T>>();
			cell->HasRun = true;
			it = cache.Entries.emplace(key, typename Cache::Entry{.Cell = cell})
					 .first;

			detail::restart<T>(
				store,
				id,
				cell,
				detail::invokeFactory<T>(
					[&]() -> decltype(auto) { return loader(key); }
				)
			);
		}

		it->second.LastUse = ++cache.Clock;

		while (cache.Entries.size() > cache.Capacity)
		{
			auto oldest = cache.Entries.end();
			for (auto cand = cache.Entries.begin(); cand != cache.Entries.end();
				 ++cand)
			{
				if (cand->first == key)
				{
					continue;
				}

				if (oldest == cache.Entries.end() ||
					cand->second.LastUse < oldest->second.LastUse)
				{
					oldest = cand;
				}
			}

			if (oldest == cache.Entries.end())
			{
				break;
			}

			oldest->second.Cell->Dead = true;
			if (oldest->second.Cell->Inflight)
			{
				oldest->second.Cell->Inflight->Cancel();
			}
			cache.Entries.erase(oldest);
		}

		return detail::snapshot<T>(*it->second.Cell);
	}

	struct Transition
	{
		bool Pending = false;
		std::function<void(std::function<void()>)> Start;
	};

	inline auto useTransition() -> Transition
	{
		auto& f = detail::currentFrame();
		std::uint32_t hook = f.NextHook++;
		detail::HookStore& store = *f.Store;
		detail::NodeId id = f.Component;

		using Slot = std::shared_ptr<detail::TransitionSlot>;
		Slot& slot = store.GetOrCreate<Slot>(id, hook, Slot{});
		if (slot == nullptr)
		{
			slot = std::make_shared<detail::TransitionSlot>();
			Slot cell = slot;
			std::function<void()> cancel = [cell]() -> void
			{
				cell->Dead = true;
				if (cell->Timer != 0)
				{
					mocca::clearTimer(cell->Timer);
					cell->Timer = 0;
				}
			};

			store.PushUnmount(id, cancel);
			store.PushReviver(
				id,
				[&store, id, cell, cancel]() -> void
				{
					if (!cell->Dead)
					{
						return;
					}

					cell->Dead = false;
					store.PushUnmount(id, cancel);
				}
			);
		}

		Slot cell = slot;
		detail::HookStore* s = &store;

		Transition out;
		out.Pending = cell->Pending;
		out.Start = [s, id, cell](std::function<void()> fn) -> void
		{
			if (cell->Dead || fn == nullptr)
			{
				return;
			}

			if (cell->Timer != 0)
			{
				mocca::clearTimer(cell->Timer);
				cell->Timer = 0;
			}

			cell->Pending = true;
			cell->Timer = mocca::setTimeout(
				0.0,
				[s, id, cell, fn = std::move(fn)]() -> void
				{
					cell->Timer = 0;
					if (cell->Dead)
					{
						return;
					}

					cell->Pending = false;
					fn();
					detail::notifyAsync(*s, id);
				}
			);
		};

		return out;
	}

	namespace detail
	{
		inline auto
		timerHookSlot(HookStore& store, NodeId id, std::uint32_t hook)
			-> std::shared_ptr<TimerHookSlot>
		{
			using Slot = std::shared_ptr<TimerHookSlot>;

			Slot& slot = store.GetOrCreate<Slot>(id, hook, Slot{});
			if (slot == nullptr)
			{
				slot = std::make_shared<TimerHookSlot>();
				Slot cell = slot;
				store.PushUnmount(
					id,
					[cell]() -> void
					{
						cell->Dead = true;
						if (cell->Timer != 0)
						{
							mocca::clearTimer(cell->Timer);
							cell->Timer = 0;
						}
						cell->Armed = false;
					}
				);
			}

			return slot;
		}
	}

	template <typename Fn> void useTimeout(Fn fn, double ms)
	{
		auto& f = detail::currentFrame();
		std::uint32_t hook = f.NextHook++;
		detail::HookStore& store = *f.Store;
		detail::NodeId id = f.Component;

		auto cell = detail::timerHookSlot(store, id, hook);
		cell->Fn = [fn]() -> void { fn(); };

		if (cell->Armed && cell->Ms == ms)
		{
			return;
		}

		if (cell->Timer != 0)
		{
			mocca::clearTimer(cell->Timer);
			cell->Timer = 0;
		}

		cell->Ms = ms;
		cell->Armed = true;
		cell->Timer = mocca::setTimeout(
			ms,
			[cell]() -> void
			{
				cell->Timer = 0;
				cell->Armed = false;
				if (cell->Dead)
				{
					return;
				}

				if (cell->Fn)
				{
					cell->Fn();
				}
			}
		);
	}

	template <typename Fn> void useInterval(Fn fn, double ms)
	{
		auto& f = detail::currentFrame();
		std::uint32_t hook = f.NextHook++;
		detail::HookStore& store = *f.Store;
		detail::NodeId id = f.Component;

		auto cell = detail::timerHookSlot(store, id, hook);
		cell->Fn = [fn]() -> void { fn(); };

		if (cell->Armed && cell->Ms == ms)
		{
			return;
		}

		if (cell->Timer != 0)
		{
			mocca::clearTimer(cell->Timer);
			cell->Timer = 0;
		}

		cell->Ms = ms;
		cell->Armed = true;
		cell->Timer = mocca::setInterval(
			ms,
			[cell]() -> void
			{
				if (cell->Dead)
				{
					return;
				}

				if (cell->Fn)
				{
					cell->Fn();
				}
			}
		);
	}

	template <typename Fn> void useFrame(Fn fn)
	{
		auto& f = detail::currentFrame();
		std::uint32_t hook = f.NextHook++;
		detail::HookStore& store = *f.Store;
		detail::NodeId id = f.Component;

		auto cell = detail::timerHookSlot(store, id, hook);
		cell->Fn = [fn]() -> void { fn(); };

		if (cell->Armed)
		{
			return;
		}

		cell->Ms = 0.0;
		cell->Armed = true;
		cell->Timer = mocca::setInterval(
			0.0,
			[cell]() -> void
			{
				if (cell->Dead)
				{
					return;
				}

				if (cell->Fn)
				{
					cell->Fn();
				}
			}
		);
	}
}
