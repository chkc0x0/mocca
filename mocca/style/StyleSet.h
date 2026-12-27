#pragma once
#include "StyleList.h"
#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <vector>

namespace mocca::styles
{
	enum class StyleDependency : std::uint8_t
	{
		None = 0,
		Em = 1U << 0,
		Rem = 1U << 1,
		FontMetrics = 1U << 2,
		RootMetrics = 1U << 3,
		LineHeight = 1U << 4,
		RootLine = 1U << 5,
		Viewport = 1U << 6,
		Container = 1U << 7,
	};

	inline constexpr std::uint8_t ViewportDependencyMask =
		static_cast<std::uint8_t>(StyleDependency::Viewport) |
		static_cast<std::uint8_t>(StyleDependency::Container);
	inline constexpr std::uint8_t RootDependencyMask =
		static_cast<std::uint8_t>(StyleDependency::Rem) |
		static_cast<std::uint8_t>(StyleDependency::RootMetrics) |
		static_cast<std::uint8_t>(StyleDependency::RootLine);

	auto computeStyleDependencies(std::span<const StyleEntry> entries)
		-> std::uint8_t;

	enum class StyleChange : std::uint8_t
	{
		Added,
		Removed,
		Changed,
	};

	class StyleSet
	{
	public:
		StyleSet() = default;
		explicit StyleSet(const StyleList& list)
		{
			Assign(list);
		}

		auto Assign(const StyleList& list) -> bool;

		[[nodiscard]] auto DependentGroups() const -> std::uint8_t
		{
			return _depGroups;
		}

		[[nodiscard]] auto Dependencies() const -> std::uint8_t
		{
			return _depUnits;
		}

		[[nodiscard]] auto Find(StyleProperty p) const -> const StyleEntry*;

		[[nodiscard]] auto Entries() const -> std::span<const StyleEntry>
		{
			return _entries;
		}
		[[nodiscard]] auto Size() const -> std::size_t
		{
			return _entries.size();
		}
		[[nodiscard]] auto Empty() const -> bool
		{
			return _entries.empty();
		}
		[[nodiscard]] auto begin() const
		{
			return _entries.begin();
		}
		[[nodiscard]] auto end() const
		{
			return _entries.end();
		}

		using StyleChangeFn = std::function<
			void(StyleChange, const StyleEntry*, const StyleEntry*)>;

		static void DiffStyles(
			std::span<const StyleEntry> before,
			std::span<const StyleEntry> after,
			StyleChangeFn&& onChange
		);

	private:
		std::vector<StyleEntry> _entries;
		std::uint8_t _depGroups = InheritedGroupBit;
		std::uint8_t _depUnits = 0;
	};
}
