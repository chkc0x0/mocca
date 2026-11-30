#include "behaviors/Slot.h"
#include "core/HookFrame.h"
#include <mutex>
#include <string>
#include <unordered_map>

namespace mocca::behaviors
{
	auto slot(std::string_view name) -> SlotId
	{
		static std::mutex mutex;
		static std::unordered_map<std::string, std::uint32_t> names;
		static std::uint32_t next = 0;

		std::scoped_lock lock(mutex);

		auto it = names.find(std::string(name));
		if (it != names.end())
		{
			return SlotId{.Value = it->second};
		}

		std::uint32_t id = ++next;
		names.emplace(std::string(name), id);
		return SlotId{.Value = id};
	}

	auto SlotRegistry::KeyHash::operator()(const Key& key) const noexcept
		-> std::size_t
	{
		auto seed = static_cast<std::size_t>(key.Slot.Value);
		mocca::detail::hashCombine(seed, static_cast<std::size_t>(key.Item));
		mocca::detail::hashCombine(seed, static_cast<std::size_t>(key.Owner));
		return seed;
	}

	void SlotRegistry::Register(
		SlotId id,
		std::uint64_t item,
		NodeRef* ref,
		detail::NodeId owner
	)
	{
		if (id.Value == 0)
		{
			return;
		}

		detail::NodeId node = ref != nullptr ? ref->Id() : 0;
		auto* surface = ref != nullptr ? ref->Surface() : nullptr;

		Key key{.Slot = id, .Item = item, .Owner = owner};
		_entries[key] = SlotEntry{
			.Slot = id,
			.Item = item,
			.Node = node,
			.Owner = owner,
			.Surface = surface,
		};
	}

	void
	SlotRegistry::Unregister(SlotId id, std::uint64_t item, detail::NodeId owner)
	{
		_entries.erase(Key{.Slot = id, .Item = item, .Owner = owner});
	}

	void SlotRegistry::ClearOwner(detail::NodeId owner)
	{
		std::erase_if(
			_entries,
			[owner](const auto& entry) -> auto
			{ return entry.second.Owner == owner; }
		);
	}

	void SlotRegistry::Clear()
	{
		_entries.clear();
	}

	auto SlotRegistry::Find(SlotId id, std::uint64_t item) const
		-> const SlotEntry*
	{
		for (const auto& [Key, Entry] : _entries)
		{
			if (Key.Slot == id && Key.Item == item)
			{
				return &Entry;
			}
		}

		return nullptr;
	}

	auto SlotRegistry::FindNode(SlotId id, std::uint64_t item) const
		-> detail::NodeId
	{
		const auto* entry = Find(id, item);
		return entry != nullptr ? entry->Node : 0;
	}

	auto SlotRegistry::All(SlotId id) const
		-> std::vector<const SlotEntry*>
	{
		std::vector<const SlotEntry*> out;
		for (const auto& [Key, Entry] : _entries)
		{
			if (Key.Slot == id)
			{
				out.push_back(&Entry);
			}
		}

		return out;
	}
}
