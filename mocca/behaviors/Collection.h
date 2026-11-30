#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace mocca::behaviors
{
	struct CollectionSource
	{
		std::uint64_t Id = 0;
		std::string Text;
		bool Disabled = false;
		std::uint64_t Group = 0;
	};

	struct CollectionGroup
	{
		std::uint64_t Id = 0;
		std::string Text;
	};

	struct CollectionItem
	{
		std::uint64_t Id = 0;
		std::string Text;
		bool Disabled = false;
		std::uint64_t Group = 0;
		int Index = 0;
	};

	auto fuzzyScore(std::string_view text, std::string_view needle) -> int;

	class Collection
	{
	public:
		Collection() = default;
		Collection(
			std::vector<CollectionItem> items,
			std::vector<CollectionGroup> groups = {}
		);

		[[nodiscard]] auto Items() const -> const std::vector<CollectionItem>&
		{
			return _items;
		}

		[[nodiscard]] auto Groups() const -> const std::vector<CollectionGroup>&
		{
			return _groups;
		}

		[[nodiscard]] auto Count() const -> std::size_t
		{
			return _items.size();
		}

		[[nodiscard]] auto Empty() const -> bool
		{
			return _items.empty();
		}

		[[nodiscard]] auto ItemAt(std::size_t index) const
			-> const CollectionItem*;
		[[nodiscard]] auto ItemById(std::uint64_t id) const
			-> const CollectionItem*;
		[[nodiscard]] auto IndexOfId(std::uint64_t id) const -> int;

		[[nodiscard]] auto Filtered(
			const std::function<bool(const CollectionItem&)>& predicate
		) const -> Collection;
		[[nodiscard]] auto FilteredText(std::string_view query) const
			-> Collection;
		[[nodiscard]] auto FilteredFuzzy(std::string_view query) const
			-> Collection;

		static auto Flatten(
			std::vector<CollectionSource> sources,
			std::vector<CollectionGroup> groups = {}
		) -> Collection;

	private:
		void _reindex();

		std::vector<CollectionItem> _items;
		std::vector<CollectionGroup> _groups;
	};
}
