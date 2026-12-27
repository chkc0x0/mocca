#include "style/StyleSet.h"
#include "core/Application.h"
#include <algorithm>
#include <cstring>

namespace mocca::styles
{
	auto dependencyForLength(const Length& length) -> std::uint8_t
	{
		switch (length.Unit)
		{
		case LengthUnit::Em:
			return static_cast<std::uint8_t>(StyleDependency::Em);
		case LengthUnit::Rem:
			return static_cast<std::uint8_t>(StyleDependency::Rem);
		case LengthUnit::Ex:
		case LengthUnit::Cap:
		case LengthUnit::Ch:
		case LengthUnit::Ic:
			return static_cast<std::uint8_t>(StyleDependency::FontMetrics);
		case LengthUnit::Rex:
		case LengthUnit::Rcap:
		case LengthUnit::Rch:
		case LengthUnit::Ric:
			return static_cast<std::uint8_t>(StyleDependency::RootMetrics);
		case LengthUnit::Lh:
			return static_cast<std::uint8_t>(StyleDependency::LineHeight);
		case LengthUnit::Rlh:
			return static_cast<std::uint8_t>(StyleDependency::RootLine);
		default:
			if (detail::isViewportUnit(length.Unit))
			{
				return static_cast<std::uint8_t>(StyleDependency::Viewport);
			}
			if (detail::isContainerUnit(length.Unit))
			{
				return static_cast<std::uint8_t>(
					static_cast<std::uint8_t>(StyleDependency::Container) |
					static_cast<std::uint8_t>(StyleDependency::Viewport)
				);
			}
			return 0;
		}
	}

	auto computeStyleDependencies(std::span<const StyleEntry> entries)
		-> std::uint8_t
	{
		std::uint8_t deps = 0;
		for (const auto& entry : entries)
		{
			if (entry.Type == StyleValueType::Length)
			{
				deps |= dependencyForLength(entry.Payload.Length);
			}
			else if (
				entry.Type == StyleValueType::Handle &&
				entry.Payload.Handle != 0 &&
				(entry.Prop == StyleProperty::Translate ||
				 entry.Prop == StyleProperty::TransformOrigin) &&
				Application::main != nullptr
			)
			{
				const auto& vector = detail::resolveVector2Length(
					entry.Payload.Handle
				);
				deps |= dependencyForLength(vector.X);
				deps |= dependencyForLength(vector.Y);
			}
		}
		return deps;
	}

	auto computeDependentGroups(std::span<const StyleEntry> entries)
		-> std::uint8_t
	{
		std::uint8_t deps = InheritedGroupBit;
		for (const auto& e : entries)
		{
			if (e.Type == StyleValueType::Keyword &&
				e.Payload.Keyword == StyleKeyword::Inherit)
			{
				deps |= GroupBitsOf[static_cast<std::size_t>(e.Prop)];
			}
		}
		return deps;
	}

	auto StyleSet::Assign(const StyleList& list) -> bool
	{
		const auto& src = list.Entries();
		if (src.size() == _entries.size())
		{
			if (src.empty())
			{
				return false;
			}

			bool same = true;
			for (size_t i = 0; i < src.size(); ++i)
			{
				if (!entryEqual(_entries[i], src[i]))
				{
					same = false;
					break;
				}
			}
			if (same)
			{
				return false;
			}

			memcpy(
				static_cast<void*>(_entries.data()),
				src.data(),
				src.size() * sizeof(StyleEntry)
			);
			_depGroups = computeDependentGroups(_entries);
			_depUnits = computeStyleDependencies(_entries);
			return true;
		}

		_entries = std::vector<StyleEntry>(src.begin(), src.end());
		_depGroups = computeDependentGroups(_entries);
		_depUnits = computeStyleDependencies(_entries);
		return true;
	}

	auto StyleSet::Find(StyleProperty p) const -> const StyleEntry*
	{
		auto it = std::lower_bound(
			_entries.begin(),
			_entries.end(),
			p,
			[](const StyleEntry& e, StyleProperty k) -> bool
			{ return e.Prop < k; }
		);
		return (it != _entries.end() && (*it).Prop == p) ? &*it : nullptr;
	}

	void StyleSet::DiffStyles(
		std::span<const StyleEntry> before,
		std::span<const StyleEntry> after,
		StyleChangeFn&& onChange
	)
	{
		size_t i = 0;
		size_t j = 0;
		while (i < before.size() || j < after.size())
		{
			if (j == after.size() ||
				(i < before.size() && before[i].Prop < after[j].Prop))
			{
				onChange(
					StyleChange::Removed,
					&before[i],
					static_cast<const StyleEntry*>(nullptr)
				);
				++i;
			}
			else if (i == before.size() || after[j].Prop < before[i].Prop)
			{
				onChange(
					StyleChange::Added,
					static_cast<const StyleEntry*>(nullptr),
					&after[j]
				);
				++j;
			}
			else
			{
				if (!entryEqual(before[i], after[j]))
				{
					onChange(StyleChange::Changed, &before[i], &after[j]);
				}
				++i;
				++j;
			}
		}
	}
}
