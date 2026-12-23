#include "style/StyleSheet.h"
#include "core/Node.h"
#include "core/Part.h"
#include <algorithm>
#include <utility>

namespace mocca::styles
{
	struct Match
	{
		std::uint32_t Specificity = 0;
		std::uint32_t Order = 0;
		const StyleList* Declarations = nullptr;
	};

	void sortCascade(std::vector<Match>& matches)
	{
		std::ranges::stable_sort(
			matches,
			[](const Match& a, const Match& b) -> bool
			{
				if (a.Specificity != b.Specificity)
				{
					return a.Specificity < b.Specificity;
				}
				return a.Order < b.Order;
			}
		);
	}

	auto StyleSheet::Add(std::string_view selector, StyleList declarations)
		-> bool
	{
		Selector parsed{selector};
		if (!parsed.Valid())
		{
			return false;
		}

		StyleRule rule{
			.Selector = std::move(parsed),
			.Declarations = std::move(declarations),
			.Order = _order++,
		};
		rule.Specificity = rule.Selector.Specificity();

		auto at = std::upper_bound(
			_rules.begin(),
			_rules.end(),
			rule.Specificity,
			[](std::uint32_t spec, const StyleRule& r) -> bool
			{ return spec < r.Specificity; }
		);

		_structural = _structural || rule.Selector.Structural();
		_rules.insert(at, std::move(rule));
		return true;
	}

	namespace
	{
		template <class F>
		void ForEachScopes(const mocca::detail::Node& from, F&& fn)
		{
			const StyleSheet* reached[8];
			std::size_t count = 0;

			std::uint32_t level = 0;
			for (const mocca::detail::Node* n = &from; n != nullptr;
				 n = n->Parent, ++level)
			{
				if (n->Sheet.Empty() || level > n->Sheet.Sheet->Depth)
				{
					continue;
				}

				if (count < std::size(reached))
				{
					reached[count++] = n->Sheet.Sheet;
				}
			}

			for (std::size_t i = 0; i < count; ++i)
			{
				fn(*reached[i]);
			}
		}
	}

	void
	SheetScope::ResolveInto(StyleList& out, const mocca::detail::Node& node)
	{
		ForEachScopes(
			node,
			[&](const StyleSheet& sheet) -> void
			{ sheet.ResolveInto(out, node); }
		);
	}

	void SheetScope::ResolvePartInto(
		StyleList& out,
		const mocca::detail::Node& host,
		const Part& part
	)
	{
		ForEachScopes(
			host,
			[&](const StyleSheet& sheet) -> void
			{ out.Add(sheet.ResolvePart(host, part)); }
		);
	}

	auto StyleSheet::ResolveInto(
		StyleList& out,
		const mocca::detail::Node& node
	) const -> void
	{
		std::vector<Match> matches;
		matches.reserve(_rules.size());

		for (const StyleRule& rule : _rules)
		{
			std::uint32_t spec = rule.Selector.SpecificityFor(node);
			if (spec == 0)
			{
				continue;
			}

			matches.push_back(
				Match{
					.Specificity = spec,
					.Order = rule.Order,
					.Declarations = &rule.Declarations,
				}
			);
		}

		sortCascade(matches);

		for (const Match& m : matches)
		{
			out.Add(*m.Declarations);
		}
	}

	auto StyleSheet::Resolve(const mocca::detail::Node& node) const -> StyleList
	{
		StyleList out;
		ResolveInto(out, node);
		return out;
	}

	auto StyleSheet::ResolvePart(
		const mocca::detail::Node& host,
		const Part& part
	) const -> StyleList
	{
		StyleList out;

		std::vector<Match> matches;
		for (const StyleRule& rule : _rules)
		{
			std::uint32_t spec = rule.Selector.SpecificityForPart(host, part);
			if (spec == 0)
			{
				continue;
			}

			matches.push_back(
				Match{
					.Specificity = spec,
					.Order = rule.Order,
					.Declarations = &rule.Declarations,
				}
			);
		}

		sortCascade(matches);

		for (const Match& m : matches)
		{
			out.Add(*m.Declarations);
		}

		return out;
	}

	void StyleSheet::Clear()
	{
		_rules.clear();
		_order = 0;
		_structural = false;
	}

	auto StyleSheetList::Add(StyleSheet sheet) -> SheetId
	{
		SheetId id = _nextId++;
		_structural = _structural || sheet.Structural();
		_sheets.push_back(Entry{.Id = id, .Sheet = std::move(sheet)});
		++_version;
		return id;
	}

	auto StyleSheetList::Add(SheetId id, StyleSheet sheet) -> SheetId
	{
		std::erase_if(
			_sheets,
			[id](const Entry& e) -> bool { return e.Id == id; }
		);

		if (id == InvalidSheet)
		{
			id = _nextId++;
		}
		else if (id >= _nextId)
		{
			_nextId = id + 1;
		}

		_structural = _structural || sheet.Structural();
		_sheets.push_back(Entry{.Id = id, .Sheet = std::move(sheet)});
		++_version;
		return id;
	}

	void StyleSheetList::_recomputeStructural()
	{
		_structural = false;
		for (const Entry& e : _sheets)
		{
			_structural = _structural || e.Sheet.Structural();
		}
	}

	auto StyleSheetList::Remove(SheetId id) -> bool
	{
		if (id == InvalidSheet)
		{
			return false;
		}

		if (std::erase_if(
				_sheets,
				[id](const Entry& e) -> bool { return e.Id == id; }
			) == 0)
		{
			return false;
		}

		++_version;
		_recomputeStructural();
		return true;
	}

	void StyleSheetList::Clear()
	{
		_sheets.clear();
		_structural = false;
		++_version;
	}

	auto StyleSheetList::Get(SheetId id) -> StyleSheet*
	{
		for (Entry& e : _sheets)
		{
			if (e.Id == id)
			{
				return &e.Sheet;
			}
		}
		return nullptr;
	}

	auto StyleSheetList::Get(SheetId id) const -> const StyleSheet*
	{
		for (const Entry& e : _sheets)
		{
			if (e.Id == id)
			{
				return &e.Sheet;
			}
		}
		return nullptr;
	}

	void StyleSheetList::ResolveInto(
		StyleList& out,
		const mocca::detail::Node& node
	) const
	{
		for (const Entry& entry : _sheets)
		{
			entry.Sheet.ResolveInto(out, node);
		}
	}

	auto StyleSheetList::Resolve(const mocca::detail::Node& node) const
		-> StyleList
	{
		StyleList out;
		ResolveInto(out, node);
		return out;
	}

	void StyleSheetList::ResolvePartInto(
		StyleList& out,
		const mocca::detail::Node& host,
		const Part& part
	) const
	{
		for (const Entry& entry : _sheets)
		{
			out.Add(entry.Sheet.ResolvePart(host, part));
		}
	}

	auto StyleSheetList::ResolvePart(
		const mocca::detail::Node& host,
		const Part& part
	) const -> StyleList
	{
		StyleList out;
		ResolvePartInto(out, host, part);
		return out;
	}
}
