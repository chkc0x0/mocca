#include "style/StyleSheet.h"
#include "core/Node.h"
#include "core/Part.h"
#include <algorithm>
#include <utility>

namespace mocca::styles
{
	auto StyleSheet::Add(std::string_view selector, StyleList declarations) -> bool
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

		_rules.insert(at, std::move(rule));
		return true;
	}

	auto StyleSheet::Resolve(const mocca::detail::Node& node) const -> StyleList
	{
		StyleList out;

		for (const StyleRule& rule : _rules)
		{
			if (rule.Selector.Matches(node))
			{
				out.Add(rule.Declarations);
			}
		}

		return out;
	}

	auto StyleSheet::ResolvePart(const mocca::detail::Node& host, const Part& part) const
		-> StyleList
	{
		StyleList out;

		for (const StyleRule& rule : _rules)
		{
			if (rule.Selector.MatchesPart(host, part))
			{
				out.Add(rule.Declarations);
			}
		}

		return out;
	}

	void StyleSheet::Clear()
	{
		_rules.clear();
		_order = 0;
	}
}
