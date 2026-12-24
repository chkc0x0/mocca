#pragma once
#include "ComponentName.h"
#include "ComponentRegistry.h"
#include "core/Element.h"
#include "style/StyleSheet.h"
#include <concepts>
#include <string>
#include <vector>

namespace mocca::widgets
{
#define mc_baseComponentProps                                                  \
	mocca::ElementKey Key = mc_keyNone;                                        \
	mocca::NodeRef* Ref = nullptr;                                             \
	mocca::styles::StyleList Style;                                            \
	mocca::aria::A11y A11y = nullptr;                                          \
	std::string Id;                                                            \
	std::string Class;                                                         \
	mocca::styles::SheetScope Sheet

#define mc_childComponentProps std::vector<Element> Children

	template <class P>
	concept BaseProps = std::move_constructible<P> && requires(P p) {
		{ p.Key } -> std::convertible_to<ElementKey>;
		{ p.Style } -> std::convertible_to<styles::StyleList>;
		{ p.A11y } -> std::convertible_to<aria::A11y>;
		{ p.Ref } -> std::convertible_to<NodeRef*>;
		{ p.Id } -> std::convertible_to<std::string>;
		{ p.Class } -> std::convertible_to<std::string>;
		{ p.Sheet } -> std::convertible_to<styles::SheetScope>;
	};

	template <class P>
	concept ChildProps = std::move_constructible<P> && BaseProps<P> &&
						 requires(P p) {
							 {
								 p.Children
							 } -> std::convertible_to<std::vector<Element>>;
						 };

	template <class P>
	concept PropsType = ChildProps<P> || BaseProps<P>;

	struct BaseComponentProps
	{
		mc_baseComponentProps;
	};

	struct ChildComponentProps
	{
		mc_baseComponentProps;
		mc_childComponentProps;
	};

	template <class Derived, PropsType Props> struct Component
	{
	public:
		using ComponentProps = Props;

		static auto DefaultRenderer() -> ComponentPropsFn
		{
			static const ComponentPropsFn Fn = mocca::detail::bindProps<Props>(
				[](const Props& props) -> Element
				{ return Derived{}._render(props); }
			);

			return Fn;
		}

		auto operator()(const Props& p = {}) const -> Element
		{
			return mocca::componentErased(
				ComponentRegistry::Renderer<Derived>(),
				p,
				mocca::detail::componentName<Derived>(),
				ComponentDescriptor{
					.Key = p.Key,
					.Id = p.Id,
					.Class = p.Class,
					.Type = static_cast<std::uint64_t>(componentKey<Derived>()),
					.Sheet = p.Sheet,
				}
			);
		}

		friend Derived;
	};
}

#define mc_defineComponentHead(name, props)                                    \
	struct name##_t : mocca::widgets::Component<name##_t, props>

#define mc_defineComponentBody(name, props)                                    \
private:                                                                       \
	friend struct mocca::widgets::Component<name##_t, props>;                  \
	auto _render(const props&) const -> mocca::Element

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
	static constexpr name##_t name                                             \
	{                                                                          \
	}
