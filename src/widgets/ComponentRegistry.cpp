#include "widgets/ComponentRegistry.h"
#include <deque>
#include <mutex>
#include <ranges>
#include <unordered_map>
#include <vector>

namespace mocca::widgets
{
	struct Slot
	{
		ComponentPropsFn Default;
		ComponentPropsFn Current;
		std::uint64_t Stamp = 0;
	};

	struct Layer
	{
		std::unordered_map<std::uint64_t, ComponentPropsFn> Entries;
	};

	struct Stack
	{
		std::mutex Mutex;
		std::deque<Slot> Slots;
		std::unordered_map<std::uint64_t, Slot*> Index;
		std::vector<Layer> Layers{1};
		std::uint64_t Generation = 1;
	};

	auto stack() -> Stack&
	{
		static Stack State;
		return State;
	}

	auto claim(Stack& state, ComponentKey key) -> Slot&
	{
		if (auto it = state.Index.find(key.Value); it != state.Index.end())
		{
			return *it->second;
		}

		auto& slot = state.Slots.emplace_back();
		state.Index.emplace(key.Value, &slot);
		return slot;
	}

	auto entry(Stack& state, std::uint64_t key) -> const ComponentPropsFn*
	{
		for (auto & Layer : std::views::reverse(state.Layers))
		{
			if (auto it = Layer.Entries.find(key); it != Layer.Entries.end())
			{
				return &it->second;
			}
		}

		return nullptr;
	}

	auto ComponentRegistry::Push() -> void
	{
		std::scoped_lock lock(stack().Mutex);
		stack().Layers.emplace_back();
		stack().Generation++;
	}

	auto ComponentRegistry::Pop() -> bool
	{
		std::scoped_lock lock(stack().Mutex);

		auto& state = stack();
		if (state.Layers.size() <= 1)
		{
			return false;
		}

		state.Layers.pop_back();
		state.Generation++;
		return true;
	}

	auto ComponentRegistry::Depth() -> std::size_t
	{
		std::scoped_lock lock(stack().Mutex);
		return stack().Layers.size();
	}

	auto ComponentRegistry::Count() -> std::size_t
	{
		std::scoped_lock lock(stack().Mutex);

		std::size_t count = 0;
		for (const auto& layer : stack().Layers)
		{
			count += layer.Entries.size();
		}

		return count;
	}

	auto ComponentRegistry::Replace(ComponentKey key, ComponentPropsFn fn)
		-> void
	{
		std::scoped_lock lock(stack().Mutex);

		auto& state = stack();
		state.Layers.back().Entries.insert_or_assign(key.Value, std::move(fn));
		state.Generation++;
	}

	auto ComponentRegistry::Restore(ComponentKey key) -> bool
	{
		std::scoped_lock lock(stack().Mutex);

		auto& state = stack();
		bool removed = false;
		for (auto& layer : state.Layers)
		{
			removed = layer.Entries.erase(key.Value) > 0 || removed;
		}

		if (removed)
		{
			state.Generation++;
		}

		return removed;
	}

	auto ComponentRegistry::Reset() -> void
	{
		std::scoped_lock lock(stack().Mutex);

		auto& state = stack();
		for (auto& layer : state.Layers)
		{
			layer.Entries.clear();
		}

		state.Generation++;
	}

	auto ComponentRegistry::IsReplaced(ComponentKey key) -> bool
	{
		std::scoped_lock lock(stack().Mutex);
		return entry(stack(), key.Value) != nullptr;
	}

	auto ComponentRegistry::Resolve(ComponentKey key, ComponentPropsFn fallback)
		-> ComponentPropsFn
	{
		std::scoped_lock lock(stack().Mutex);

		auto& state = stack();
		auto& slot = claim(state, key);

		if (!slot.Default)
		{
			slot.Default = std::move(fallback);
		}

		if (slot.Stamp != state.Generation)
		{
			slot.Current = slot.Default;
			if (const auto* found = entry(state, key.Value); found != nullptr)
			{
				slot.Current = *found;
			}

			slot.Stamp = state.Generation;
		}

		return slot.Current;
	}

	auto ComponentRegistry::Generation() -> std::uint64_t
	{
		std::scoped_lock lock(stack().Mutex);
		return stack().Generation;
	}
}
