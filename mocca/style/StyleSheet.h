#pragma once
#include "StyleList.h"
#include "core/Selector.h"
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace mocca
{
	struct Part;

	namespace detail
	{
		struct Node;
	}
}

namespace mocca::styles
{
	struct StyleRule
	{
		Selector Selector;
		StyleList Declarations;
		std::uint32_t Specificity = 0;
		std::uint32_t Order = 0;
	};

	class StyleSheet
	{
	public:
		StyleSheet() = default;

		auto Add(std::string_view selector, StyleList declarations) -> bool;

		template <class... Items>
			requires(
				sizeof...(Items) > 0 && (detail::IsStyleEntry<Items> && ...)
			)
		auto Add(std::string_view selector, const Items&... items) -> bool
		{
			return Add(selector, StyleList(items...));
		}

		[[nodiscard]] auto Resolve(const mocca::detail::Node& node) const
			-> StyleList;

		[[nodiscard]] auto ResolvePart(
			const mocca::detail::Node& host,
			const Part& part
		) const -> StyleList;

		[[nodiscard]] auto Rules() const -> std::span<const StyleRule>
		{
			return _rules;
		}
		[[nodiscard]] auto Size() const -> std::size_t
		{
			return _rules.size();
		}
		[[nodiscard]] auto Empty() const -> bool
		{
			return _rules.empty();
		}
		void Clear();

	private:
		std::vector<StyleRule> _rules;
		std::uint32_t _order = 0;
	};
}
