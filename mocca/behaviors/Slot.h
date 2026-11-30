#pragma once
#include "core/NodeRef.h"
#include "core/Identifiers.h"
#include <cstdint>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace mocca::behaviors
{
	struct SlotId
	{
		std::uint32_t Value = 0;

		auto operator==(const SlotId&) const -> bool = default;
	};

	auto slot(std::string_view name) -> SlotId;

	struct SlotEntry
	{
		SlotId Slot{};
		std::uint64_t Item = 0;
		::mocca::detail::NodeId Node = 0;
		::mocca::detail::NodeId Owner = 0;
		class Surface* Surface = nullptr;
	};

	class SlotRegistry
	{
	public:
		void Register(
			SlotId id,
			std::uint64_t item,
			NodeRef* ref,
			::mocca::detail::NodeId owner
		);
		void Unregister(SlotId id, std::uint64_t item, ::mocca::detail::NodeId owner);
		void ClearOwner(::mocca::detail::NodeId owner);
		void Clear();

		[[nodiscard]] auto Find(SlotId id, std::uint64_t item) const
			-> const SlotEntry*;
		[[nodiscard]] auto FindNode(SlotId id, std::uint64_t item) const
			-> ::mocca::detail::NodeId;
		[[nodiscard]] auto All(SlotId id) const
			-> std::vector<const SlotEntry*>;
		[[nodiscard]] auto Empty() const -> bool
		{
			return _entries.empty();
		}
		[[nodiscard]] auto Count() const -> std::size_t
		{
			return _entries.size();
		}

	private:
		struct Key
		{
			SlotId Slot{};
			std::uint64_t Item = 0;
			::mocca::detail::NodeId Owner = 0;

			auto operator==(const Key&) const -> bool = default;
		};

		struct KeyHash
		{
			auto operator()(const Key& key) const noexcept -> std::size_t;
		};

		std::unordered_map<Key, SlotEntry, KeyHash> _entries;
	};
}
