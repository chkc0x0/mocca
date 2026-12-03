#include "behaviors/Collection.h"
#include "behaviors/Utils.h"
#include "core/Logger.h"
#include <algorithm>
#include <unordered_set>

namespace mocca::behaviors
{
	auto fuzzyScore(std::string_view text, std::string_view needle) -> int
	{
		if (needle.empty())
		{
			return 0;
		}

		std::size_t needleIndex = 0;
		int score = 0;
		int streak = 0;
		bool wasBoundary = true;

		for (std::size_t i = 0; i < text.size() && needleIndex < needle.size();
			 ++i)
		{
			char textChar = text[i];
			bool isBoundary = wasBoundary;

			if (foldAscii(textChar) == foldAscii(needle[needleIndex]))
			{
				score += 2;
				if (isBoundary)
				{
					score += 4;
				}
				if (i > 0 && text[i - 1] == ' ')
				{
					score += 4;
				}
				++streak;
				score += streak;
				++needleIndex;
			}
			else
			{
				streak = 0;
			}

			wasBoundary = textChar == ' ' || textChar == '-' ||
						  textChar == '_' || textChar == '.';
		}

		if (needleIndex < needle.size())
		{
			return -1;
		}

		return score - static_cast<int>(text.size());
	}

	Collection::Collection(
		std::vector<CollectionItem> items,
		std::vector<CollectionGroup> groups
	)
		: _items(std::move(items)), _groups(std::move(groups))
	{
		_reindex();
	}

	void Collection::_reindex()
	{
		for (std::size_t i = 0; i < _items.size(); ++i)
		{
			_items[i].Index = static_cast<int>(i);
		}
	}

	auto Collection::ItemAt(std::size_t index) const -> const CollectionItem*
	{
		if (index >= _items.size())
		{
			return nullptr;
		}

		return &_items[index];
	}

	auto Collection::ItemById(std::uint64_t id) const -> const CollectionItem*
	{
		for (const auto& item : _items)
		{
			if (item.Id == id)
			{
				return &item;
			}
		}

		return nullptr;
	}

	auto Collection::IndexOfId(std::uint64_t id) const -> int
	{
		for (std::size_t i = 0; i < _items.size(); ++i)
		{
			if (_items[i].Id == id)
			{
				return static_cast<int>(i);
			}
		}

		return -1;
	}

	auto Collection::Filtered(
		const std::function<bool(const CollectionItem&)>& predicate
	) const -> Collection
	{
		std::vector<CollectionItem> kept;
		kept.reserve(_items.size());
		for (const auto& item : _items)
		{
			if (predicate(item))
			{
				kept.push_back(item);
			}
		}

		return Collection{std::move(kept), _groups};
	}

	auto Collection::FilteredText(std::string_view query) const -> Collection
	{
		if (query.empty())
		{
			return *this;
		}

		std::string folded;
		folded.reserve(query.size());
		for (char c : query)
		{
			folded.push_back(foldAscii(c));
		}

		return Filtered(
			[&folded](const CollectionItem& item) -> bool
			{
				if (folded.size() > item.Text.size())
				{
					return false;
				}

				for (std::size_t i = 0; i + folded.size() <= item.Text.size();
					 ++i)
				{
					bool match = true;
					for (std::size_t j = 0; j < folded.size(); ++j)
					{
						if (foldAscii(item.Text[i + j]) != folded[j])
						{
							match = false;
							break;
						}
					}
					if (match)
					{
						return true;
					}
				}

				return false;
			}
		);
	}

	auto Collection::FilteredFuzzy(std::string_view query) const -> Collection
	{
		if (query.empty())
		{
			return *this;
		}

		std::vector<std::pair<int, const CollectionItem*>> scored;
		scored.reserve(_items.size());
		for (const auto& item : _items)
		{
			int score = fuzzyScore(item.Text, query);
			if (score >= 0)
			{
				scored.emplace_back(score, &item);
			}
		}

		std::stable_sort(
			scored.begin(),
			scored.end(),
			[](const auto& a, const auto& b) -> bool
			{ return a.first > b.first; }
		);

		std::vector<CollectionItem> kept;
		kept.reserve(scored.size());
		for (const auto& entry : scored)
		{
			kept.push_back(*entry.second);
		}

		return Collection{std::move(kept), _groups};
	}

	auto Collection::Flatten(
		std::vector<CollectionSource> sources,
		std::vector<CollectionGroup> groups
	) -> Collection
	{
		std::vector<CollectionItem> items;
		items.reserve(sources.size());
		std::unordered_set<std::uint64_t> seen;
		seen.reserve(sources.size());
		for (auto& source : sources)
		{
			if (source.Id != 0 && !seen.insert(source.Id).second)
			{
				mc_warning(
					"collection: duplicate item id {} (item '{}'); item ids "
					"must be unique",
					source.Id,
					source.Text
				);
			}

			items.push_back({
				.Id = source.Id,
				.Text = std::move(source.Text),
				.Disabled = source.Disabled,
				.Group = source.Group,
			});
		}

		return Collection{std::move(items), std::move(groups)};
	}
}
