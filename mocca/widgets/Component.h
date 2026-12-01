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

	template <class Derived, PropsType Props> struct Component
	{
	public:
		auto operator()(const Props& p) const -> Element
		{
			return component(
				[](const Props& props) -> auto
				{ return Derived{}._render(props); },
				std::move(p),
				{.Key = p.Key}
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
