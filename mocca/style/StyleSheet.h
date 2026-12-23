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
		class Selector Selector;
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

		void ResolveInto(StyleList& out, const mocca::detail::Node& node) const;

		[[nodiscard]] auto ResolvePart(
			const mocca::detail::Node& host,
			const Part& part
		) const -> StyleList;

		[[nodiscard]] auto Structural() const -> bool
		{
			return _structural;
		}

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

		std::uint32_t Depth = 3;

	private:
		std::vector<StyleRule> _rules;
		std::uint32_t _order = 0;
		bool _structural = false;
	};

	struct SheetScope
	{
		const StyleSheet* Sheet = nullptr;

		[[nodiscard]] auto Empty() const -> bool
		{
			return Sheet == nullptr || Sheet->Empty();
		}

		static void
		ResolveInto(StyleList& out, const mocca::detail::Node& node);

		static void ResolvePartInto(
			StyleList& out,
			const mocca::detail::Node& host,
			const Part& part
		);
	};

	class StyleSheetList
	{
	public:
		using SheetId = std::uint64_t;
		static constexpr SheetId InvalidSheet = 0;

		struct Entry
		{
			SheetId Id = InvalidSheet;
			StyleSheet Sheet;
		};

		StyleSheetList() = default;

		auto Add(StyleSheet sheet) -> SheetId;
		auto Add(SheetId id, StyleSheet sheet) -> SheetId;

		auto Remove(SheetId id) -> bool;
		void Clear();

		[[nodiscard]] auto Version() const -> std::uint64_t
		{
			return _version;
		}

		[[nodiscard]] auto Get(SheetId id) -> StyleSheet*;
		[[nodiscard]] auto Get(SheetId id) const -> const StyleSheet*;

		[[nodiscard]] auto Entries() const -> std::span<const Entry>
		{
			return _sheets;
		}
		[[nodiscard]] auto Size() const -> std::size_t
		{
			return _sheets.size();
		}
		[[nodiscard]] auto Empty() const -> bool
		{
			return _sheets.empty();
		}

		[[nodiscard]] auto Resolve(const mocca::detail::Node& node) const
			-> StyleList;

		void ResolveInto(StyleList& out, const mocca::detail::Node& node) const;

		[[nodiscard]] auto ResolvePart(
			const mocca::detail::Node& host,
			const Part& part
		) const -> StyleList;

		void ResolvePartInto(
			StyleList& out,
			const mocca::detail::Node& host,
			const Part& part
		) const;

		[[nodiscard]] auto Structural() const -> bool
		{
			return _structural;
		}

	private:
		void _recomputeStructural();

		std::vector<Entry> _sheets;
		bool _structural = false;
		std::uint64_t _version = 1;
		SheetId _nextId = 1;
	};
}