#pragma once
#include <cstdint>
#include <string_view>

namespace mocca
{
	enum class ElementState : uint16_t
	{
		None = 0,
		Hovered = 1U << 0,
		Focused = 1U << 1,
		FocusVisible = 1U << 2,
		FocusWithin = 1U << 3,
		Active = 1U << 4,
		Disabled = 1U << 5,
		Selected = 1U << 6,
		Checked = 1U << 7,
		Open = 1U << 8,
		Zombie = 1U << 9,
		InView = 1U << 10,
	};

	namespace detail
	{
		constexpr auto stateMask(ElementState state) -> std::uint32_t
		{
			return static_cast<std::uint32_t>(state);
		}

		constexpr auto stateFromName(std::string_view name) -> ElementState
		{
			if (name == "hover")
			{
				return ElementState::Hovered;
			}
			if (name == "focus")
			{
				return ElementState::Focused;
			}
			if (name == "focus-visible")
			{
				return ElementState::FocusVisible;
			}
			if (name == "focus-within")
			{
				return ElementState::FocusWithin;
			}
			if (name == "active")
			{
				return ElementState::Active;
			}
			if (name == "disabled")
			{
				return ElementState::Disabled;
			}
			if (name == "selected")
			{
				return ElementState::Selected;
			}
			if (name == "checked")
			{
				return ElementState::Checked;
			}
			if (name == "open")
			{
				return ElementState::Open;
			}
			if (name == "zombie")
			{
				return ElementState::Zombie;
			}
			if (name == "inview")
			{
				return ElementState::InView;
			}

			return ElementState::None;
		}

		constexpr auto stateName(ElementState state) -> std::string_view
		{
			switch (state)
			{
			case ElementState::Hovered:
				return "hover";
			case ElementState::Focused:
				return "focus";
			case ElementState::FocusVisible:
				return "focus-visible";
			case ElementState::FocusWithin:
				return "focus-within";
			case ElementState::Active:
				return "active";
			case ElementState::Disabled:
				return "disabled";
			case ElementState::Selected:
				return "selected";
			case ElementState::Checked:
				return "checked";
			case ElementState::Open:
				return "open";
			case ElementState::Zombie:
				return "zombie";
			case ElementState::InView:
				return "inview";
			default:
				return "";
			}
		}
	}
}
