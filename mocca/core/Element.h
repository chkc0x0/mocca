#pragma once
#include "a11y/A11y.h"
#include "core/ElementEvents.h"
#include "core/InView.h"
#include "core/Part.h"
#include "gfx/Path.h"
#include "Identifiers.h"
#include "style/StyleList.h"
#include "style/StyleSheet.h"
#include <any>
#include <concepts>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>
#include <ranges>
#include <source_location>

#define mc_keyNone 0

namespace mocca
{
	enum class FocusMode : uint8_t
	{
		None,
		Program,
		Tab,
	};

	struct Element;
	class NodeRef;

	using ComponentFn = std::function<Element()>;
	using ComponentPropsFn = std::function<Element(const std::any&)>;

	struct BoxElement
	{
		std::vector<Element> Children;
	};

	struct TextElement
	{
		std::string Content;
	};

	struct ComponentElement
	{
		ComponentPropsFn Fn;
		std::any Props;
		std::string_view Name;
		std::uint64_t Type = 0;
	};

	struct FragmentElement
	{
		std::vector<Element> Children;
	};

	struct PathElement
	{
		std::variant<std::string, gfx::Path> Source;
		std::optional<Rectangle> ViewBox;
		gfx::PathFit Fit = gfx::PathFit::Contain;
	};

	struct Element
	{
		std::variant<
			BoxElement,
			TextElement,
			ComponentElement,
			FragmentElement,
			PathElement>
			Node;
		ElementKey Key = mc_keyNone;
		styles::StyleList Style;
		styles::SheetScope Sheet;
		std::shared_ptr<EventView> Events = nullptr;
		NodeRef* Ref = nullptr;
		FocusMode Focus = FocusMode::None;
		aria::A11y A11y = nullptr;
		PartList Parts;
		std::string Id;
		std::string Class;
		InViewSpec InView;

		[[nodiscard]] auto IsBox() const -> bool
		{
			return std::holds_alternative<BoxElement>(Node);
		}
		[[nodiscard]] auto IsText() const -> bool
		{
			return std::holds_alternative<TextElement>(Node);
		}
		[[nodiscard]] auto IsComponent() const -> bool
		{
			return std::holds_alternative<ComponentElement>(Node);
		}
		[[nodiscard]] auto IsFragment() const -> bool
		{
			return std::holds_alternative<FragmentElement>(Node);
		}
		[[nodiscard]] auto IsPath() const -> bool
		{
			return std::holds_alternative<PathElement>(Node);
		}

		static auto Render(const ComponentFn& fn, std::uint64_t id) -> Element;
		static auto Render(
			const ComponentPropsFn& fn,
			const std::any& props,
			std::uint64_t id
		) -> Element;
	};

	struct BoxDescriptor
	{
	public:
		aria::A11y A11y = nullptr;
		ElementKey Key = mc_keyNone;
		styles::StyleList Style;
		EventView Events;
		std::vector<Element> Children;
		std::vector<Part> Parts;
		NodeRef* Ref = nullptr;
		FocusMode Focus = FocusMode::None;
		std::string Id;
		std::string Class;
		InViewSpec InView;
		styles::SheetScope Sheet;
	};

	struct TextDescriptor
	{
	public:
		aria::A11y A11y = nullptr;
		ElementKey Key = mc_keyNone;
		styles::StyleList Style;
		EventView Events;
		std::string Content;
		std::vector<Part> Parts;
		NodeRef* Ref = nullptr;
		FocusMode Focus = FocusMode::None;
		std::string Id;
		std::string Class;
		InViewSpec InView;
		styles::SheetScope Sheet;
	};

	struct FragmentDescriptor
	{
	public:
		aria::A11y A11y = nullptr;
		ElementKey Key = mc_keyNone;
		styles::StyleList Style;
		EventView Events;
		std::vector<Element> Children;
		NodeRef* Ref = nullptr;
		FocusMode Focus = FocusMode::None;
		std::string Id;
		std::string Class;
		InViewSpec InView;
		styles::SheetScope Sheet;
	};

	struct PathDescriptor
	{
	public:
		std::variant<std::string, gfx::Path> Source;
		std::optional<Rectangle> ViewBox;
		gfx::PathFit Fit = gfx::PathFit::Contain;
		aria::A11y A11y = nullptr;
		ElementKey Key = mc_keyNone;
		styles::StyleList Style;
		EventView Events;
		std::vector<Part> Parts;
		NodeRef* Ref = nullptr;
		FocusMode Focus = FocusMode::None;
		std::string Id;
		std::string Class;
		InViewSpec InView;
		styles::SheetScope Sheet;
	};

	struct ComponentDescriptor
	{
	public:
		ElementKey Key = mc_keyNone;
		styles::StyleList Style;
		ComponentFn Fn;
		std::string Id;
		std::string Class;
		std::uint64_t Type = 0;
		InViewSpec InView;
		styles::SheetScope Sheet;
	};

	namespace detail
	{
		inline auto passStyleDown(Element& element, const styles::StyleList& style)
			-> void
		{
			if (style.Empty())
			{
				return;
			}
	
			if (auto* fragment = std::get_if<FragmentElement>(&element.Node))
			{
				for (auto& child : fragment->Children)
				{
					passStyleDown(child, style);
				}
				return;
			}
	
			element.Style = element.Style + style;
		}
	
		inline auto passRefDown(Element& element, NodeRef* ref) -> void
		{
			if (ref == nullptr)
			{
				return;
			}
	
			Element* current = &element;
			while (auto* fragment = std::get_if<FragmentElement>(&current->Node))
			{
				if (fragment->Children.empty())
				{
					return;
				}
				current = &fragment->Children.front();
			}
	
			current->Ref = ref;
		}
	
		inline auto passSheetDown(Element& element, styles::SheetScope sheet)
			-> void
		{
			if (sheet.Empty())
			{
				return;
			}
	
			if (auto* fragment = std::get_if<FragmentElement>(&element.Node))
			{
				for (auto& child : fragment->Children)
				{
					passSheetDown(child, sheet);
				}
				return;
			}
	
			element.Sheet = sheet;
		}
		
		template <typename Props, typename Fn>
		inline auto bindProps(Fn fn) -> ComponentPropsFn
		{
			return [fn = std::move(fn)](const std::any& boxed) -> Element
			{
				const auto& componentProps = std::any_cast<const Props&>(boxed);
				auto produced = fn(componentProps);

				if constexpr (requires { componentProps.Style; })
				{
					passStyleDown(produced, componentProps.Style);
				}

				if constexpr (requires { componentProps.Ref; })
				{
					passRefDown(produced, componentProps.Ref);
				}

				if constexpr (requires { componentProps.Sheet; })
				{
					passSheetDown(produced, componentProps.Sheet);
				}

				return produced;
			};
		}
	}

	template <typename... Names>
		requires(std::convertible_to<Names, std::string_view> && ...)
	auto classes(Names&&... names) -> std::string
	{
		std::string out;

		auto add = [&out](std::string_view name) -> void
		{
			if (name.empty())
			{
				return;
			}

			if (!out.empty())
			{
				out.push_back(' ');
			}

			out.append(name);
		};
		(add(std::string_view(names)), ...);

		return out;
	}

	inline auto box(BoxDescriptor desc = {}) -> Element
	{
		return Element{
			.Node = BoxElement{.Children = std::move(desc.Children)},
			.Key = desc.Key,
			.Style = desc.Style,
			.Sheet = desc.Sheet,
			.Events = EventView::From(std::move(desc.Events)),
			.Ref = desc.Ref,
			.Focus = desc.Focus,
			.A11y = std::move(desc.A11y),
			.Parts = partList(std::move(desc.Parts)),
			.Id = std::move(desc.Id),
			.Class = std::move(desc.Class),
			.InView = desc.InView,
		};
	}

	inline auto fragment(FragmentDescriptor desc) -> Element
	{
		for (auto& child : desc.Children)
		{
			detail::passStyleDown(child, desc.Style);
		}

		return Element{
			.Node = FragmentElement{.Children = std::move(desc.Children)},
			.Key = desc.Key,
			.Style = desc.Style,
			.Sheet = desc.Sheet,
			.Events = EventView::From(std::move(desc.Events)),
			.Ref = desc.Ref,
			.Focus = desc.Focus,
			.A11y = std::move(desc.A11y),
			.Id = std::move(desc.Id),
			.Class = std::move(desc.Class),
			.InView = desc.InView,
		};
	}

	inline auto box(std::vector<Element> children, ElementKey key = mc_keyNone)
		-> Element
	{
		return Element{
			.Node = BoxElement{.Children = std::move(children)},
			.Key = key,
		};
	}

	inline auto fragment(
		std::vector<Element> children,
		ElementKey key = mc_keyNone
	) -> Element
	{
		return Element{
			.Node = FragmentElement{.Children = std::move(children)},
			.Key = key,
		};
	}

	inline auto text(TextDescriptor desc) -> Element
	{
		return Element{
			.Node = TextElement{.Content = std::move(desc.Content)},
			.Key = desc.Key,
			.Style = desc.Style,
			.Sheet = desc.Sheet,
			.Events = EventView::From(std::move(desc.Events)),
			.Ref = desc.Ref,
			.Focus = desc.Focus,
			.A11y = std::move(desc.A11y),
			.Parts = partList(std::move(desc.Parts)),
			.Id = std::move(desc.Id),
			.Class = std::move(desc.Class),
			.InView = desc.InView,
		};
	}

	inline auto text(std::string content, ElementKey key = mc_keyNone)
		-> Element
	{
		return Element{
			.Node = TextElement{.Content = std::move(content)},
			.Key = key,
		};
	}

	inline auto path(PathDescriptor desc) -> Element
	{
		return Element{
			.Node =
				PathElement{
					.Source = std::move(desc.Source),
					.ViewBox = desc.ViewBox,
					.Fit = desc.Fit,
				},
			.Key = desc.Key,
			.Style = desc.Style,
			.Sheet = desc.Sheet,
			.Events = EventView::From(std::move(desc.Events)),
			.Ref = desc.Ref,
			.Focus = desc.Focus,
			.A11y = std::move(desc.A11y),
			.Parts = partList(std::move(desc.Parts)),
			.Id = std::move(desc.Id),
			.Class = std::move(desc.Class),
			.InView = desc.InView,
		};
	}

	inline auto path(std::string data, ElementKey key = mc_keyNone) -> Element
	{
		return Element{
			.Node = PathElement{.Source = std::move(data)},
			.Key = key,
		};
	}

	inline auto path(gfx::Path geometry, ElementKey key = mc_keyNone) -> Element
	{
		return Element{
			.Node = PathElement{.Source = std::move(geometry)},
			.Key = key,
		};
	}

	inline auto component(
		ComponentDescriptor& desc,
		std::string_view name = std::source_location::current().function_name()
	) -> Element
	{
		ComponentPropsFn erased = [desc](const std::any&) -> auto
		{ return desc.Fn(); };
		return Element{
			.Node =
				ComponentElement{
					.Fn = erased,
					.Name = name,
					.Type = desc.Type,
				},
			.Key = desc.Key,
			.Style = desc.Style,
			.Sheet = desc.Sheet,
			.Id = std::move(desc.Id),
			.Class = std::move(desc.Class),
			.InView = desc.InView,
		};
	}

	inline auto componentErased(
		ComponentPropsFn fn,
		std::any props,
		std::string_view name,
		const ComponentDescriptor& desc = {}
	) -> Element
	{
		return Element{
			.Node =
				ComponentElement{
					.Fn = std::move(fn),
					.Props = std::move(props),
					.Name = name,
					.Type = desc.Type,
				},
			.Key = desc.Key,
			.Style = desc.Style,
			.Sheet = desc.Sheet,
			.Id = desc.Id,
			.Class = desc.Class,
			.InView = desc.InView,
		};
	}

	inline auto component(
		const ComponentFn& fn,
		ElementKey key = mc_keyNone,
		std::string_view name = std::source_location::current().function_name()
	) -> Element
	{
		ComponentPropsFn erased = [fn](const std::any&) -> auto
		{ return fn(); };
		return Element{
			.Node = ComponentElement{.Fn = erased, .Name = name},
			.Key = key,
		};
	}

	// do note that desc.Fn will *not* be used
	template <typename Props, typename Fn>
	inline auto component(
		Fn fn,
		Props props,
		const ComponentDescriptor& desc = {},
		std::string_view name = std::source_location::current().function_name()
	) -> Element
	{
		return Element{
			.Node =
				ComponentElement{
					.Fn = detail::bindProps<Props>(std::move(fn)),
					.Props = std::move(props),
					.Name = name,
					.Type = desc.Type,
				},
			.Key = desc.Key,
			.Style = desc.Style,
			.Sheet = desc.Sheet,
			.Id = desc.Id,
			.Class = desc.Class,
			.InView = desc.InView,
		};
	}

	template <std::ranges::range R, typename Fn>
	auto mapElements(R&& items, Fn fn) -> std::vector<Element>
	{
		auto transformed = items | std::ranges::views::transform(fn);
		return std::vector<Element>(transformed.begin(), transformed.end());
	}

	template <typename Fn>
	auto mapElements(size_t count, Fn fn) -> std::vector<Element>
	{
		std::vector<Element> result;
		result.reserve(count);

		for (size_t i = 0; i < count; ++i)
		{
			result.push_back(fn(i));
		}

		return result;
	}

	template <std::ranges::range R, typename Fn>
	auto mapElementsIndexed(R&& items, Fn fn) -> std::vector<Element>
	{
		std::vector<Element> result;
		if constexpr (std::ranges::sized_range<R>)
		{
			result.reserve(std::ranges::size(items));
		}

		size_t i = 0;
		for (auto&& item : items)
		{
			result.push_back(fn(item, i++));
		}

		return result;
	}

	template <typename Arg, typename T>
	concept ElementOrVector =
		std::same_as<std::remove_cvref_t<Arg>, T> ||
		std::same_as<std::remove_cvref_t<Arg>, std::vector<T>>;

	template <ElementOrVector<Element>... Args> auto children(Args&&... args)
	{
		std::vector<Element> out;

		auto get_size = []<typename T>(const T& item) -> std::size_t
		{
			if constexpr (std::same_as<std::remove_cvref_t<T>, Element>)
			{
				return 1;
			}
			else
			{
				return item.size();
			}
		};
		out.reserve((get_size(args) + ... + 0));

		auto append = [&]<typename T>(T&& item)
		{
			if constexpr (std::same_as<std::remove_cvref_t<T>, Element>)
			{
				out.emplace_back(std::forward<T>(item));
			}
			else
			{
				for (auto&& el : item)
				{
					out.emplace_back(std::forward_like<T>(el));
				}
			}
		};
		(append(std::forward<Args>(args)), ...);

		return out;
	}
}

namespace std
{
	template <> struct hash<mocca::ElementKey>
	{
		auto operator()(const mocca::ElementKey& key) const noexcept -> size_t
		{
			return std::hash<uint64_t>{}(static_cast<uint64_t>(key));
		}
	};
}
