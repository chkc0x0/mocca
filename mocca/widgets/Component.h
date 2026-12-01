#pragma once
#include "core/Element.h"

namespace mocca::widgets
{
	// TODO: figure out how to hook ref into first non-component/fragment child
	// TODO: pass Style down to first non-component/fragment child, merging if needed
#define mc_baseComponentProps                                                  \
	ElementKey Key = mc_keyNone;                                               \
	NodeRef* Ref = nullptr;                                                    \
	styles::StyleList Style;                                                   \
	aria::A11y A11y = nullptr

#define mc_childComponentProps std::vector<Element> Children

	template <class P>
	concept BaseProps = std::move_constructible<P> && requires(P p) {
		{ p.Key } -> std::convertible_to<ElementKey>;
		{ p.Style } -> std::convertible_to<styles::StyleList>;
		{ p.A11y } -> std::convertible_to<aria::A11y>;
		{ p.Ref } -> std::convertible_to<NodeRef*>;
	};

	template <class P>
	concept ChildProps = std::move_constructible<P> && BaseProps<P> &&
						 requires(P p) {
							 {
								 p.Children
							 } -> std::convertible_to<std::vector<Element>>;
						 };

	template <class P>
	concept PropsType = BaseProps<P> || ChildProps<P>;

	namespace detail
	{
		constexpr auto extractComponentName(std::string_view name)
			-> std::string_view
		{
			if (auto underscores = name.find('_');
				underscores != std::string_view::npos)
			{
				name = name.substr(0, underscores);
			}

			return name;
		}

		template <typename T> consteval auto className() -> std::string_view
		{
#ifdef __clang__
			constexpr std::string_view Prefix = "[T = ";
			constexpr std::string_view Suffix = "]";
			constexpr std::string_view Function = __PRETTY_FUNCTION__;
#elifdef __GNUC__
			constexpr std::string_view Prefix = "with T = ";
			constexpr std::string_view Suffix = ";";
			constexpr std::string_view Function = __PRETTY_FUNCTION__;
#elifdef _MSC_VER
			constexpr std::string_view Prefix = "class_name<";
			constexpr std::string_view Suffix = ">(void)";
			constexpr std::string_view Function = __FUNCSIG__;
#else
#	error "Unsupported compiler"
#endif

			constexpr auto Start = Function.find(Prefix) + Prefix.size();
			constexpr auto End = Function.rfind(Suffix);
			auto name = Function.substr(Start, End - Start);

			if (name.starts_with("class "))
			{
				 name.remove_prefix(6);
			}
			else if (name.starts_with("struct "))
			{
				name.remove_prefix(7);
			}

			if (auto ns_pos = name.rfind("::");
				ns_pos != std::string_view::npos)
			{
				name.remove_prefix(ns_pos + 2);
			}
			return name;
		}
	}

	template <class Derived, PropsType Props> struct Component
	{
	public:
		auto operator()(const Props& p) const -> Element
		{
			return component(
				[](const Props& props) -> auto
				{ return Derived{}._render(props); },
				std::move(p),
				{.Key = p.Key},
				detail::extractComponentName(detail::className<Derived>())
			);
		}

		friend Derived;
	};

#define mc_defineComponentHead(name, props)                                    \
	struct name##_t : Component<name##_t, props>

#define mc_defineComponentBody(name, props)                                    \
private:                                                                       \
	friend struct Component<name##_t, props>;                                  \
	auto _render(const props&) const -> Element

#define mc_defineComponent(name, props)                                        \
	mc_defineComponentHead(name, props)                                        \
	{                                                                          \
		mc_defineComponentBody(name, props);                                   \
	};                                                                         \
	inline constexpr name##_t name                                             \
	{                                                                          \
	}

#define mc_defineComponentNested(name, props)                                  \
	mc_defineComponentHead(name, props)                                        \
	{                                                                          \
		mc_defineComponentBody(name, props);                                   \
	};                                                                         \
	const name##_t name                                                        \
	{                                                                          \
	}

	struct TestProps
	{
		mc_baseComponentProps;
		mc_childComponentProps;
	};
}
