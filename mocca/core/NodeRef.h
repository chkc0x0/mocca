#pragma once
#include "core/ElementEvents.h"
#include "core/Selector.h"
#include "Identifiers.h"
#include "core/States.h"
#include "utils/Math.h"
#include <memory>
#include <string_view>
#include <typeinfo>
#include <vector>

namespace mocca
{
	class Surface;
	struct Element;

	namespace detail
	{
		struct Node;
	}

	namespace mtext
	{
		struct TextPosition;
		struct TextLayout;
	}

	class NodeRef
	{
	public:
		NodeRef() = default;

		[[nodiscard]] auto Valid() const -> bool;
		[[nodiscard]] auto Id() const -> detail::NodeId;
		[[nodiscard]] auto Surface() -> class Surface*;

		[[nodiscard]] auto Rect() const -> Rectangle;
		[[nodiscard]] auto LayoutRect() const -> Rectangle;

		[[nodiscard]] auto ElementId() const -> std::string_view;
		[[nodiscard]] auto Classes() const -> std::string_view;
		[[nodiscard]] auto HasClass(std::string_view name) const -> bool;

		[[nodiscard]] auto HasState(std::string_view name) const -> bool;
		void SetState(std::string_view name, bool on = true);
		void SetState(ElementState state, bool on = true);

		[[nodiscard]] auto Matches(const Selector& selector) const -> bool;

		[[nodiscard]] auto Closest(const Selector& selector) const -> NodeRef;

		[[nodiscard]] auto QuerySelector(const Selector& selector) const
			-> NodeRef;
		[[nodiscard]] auto QuerySelectorAll(const Selector& selector) const
			-> std::vector<NodeRef>;

		static auto FromNode(detail::Node* node) -> NodeRef;

		void ScrollIntoView();
		void ScrollRectIntoView(Rectangle target);

		[[nodiscard]] auto ScrollOffset() const -> Vector2;
		[[nodiscard]] auto ScrollExtent() const -> Vector2;
		void ScrollTo(Vector2 offset);
		void ScrollBy(Vector2 delta);

		[[nodiscard]] auto IsZombie() const -> bool;
		void ReleaseZombie();
		void Revive();

		void OnTransitionBegin(
			styles::StyleProperty prop,
			std::function<void(const TransitionComplete&)> cb
		) const;
		void OnTransitionEnd(
			styles::StyleProperty prop,
			std::function<void(const TransitionComplete&)> cb
		) const;
		void OnTransitionCancel(
			styles::StyleProperty prop,
			std::function<void(const TransitionComplete&)> cb
		) const;

		void Focus(FocusReason reason = FocusReason::Programmatic);
		void Blur();
		[[nodiscard]] auto IsFocused() const -> bool;
		[[nodiscard]] auto IsFocusVisible() const -> bool;

		template <class E> void Emit(EventKey<E> key, E& event) const
		{
			_emitImpl(key.Id, typeid(E), &event);
		}

		template <class E> void Emit(CustomEvent<E> ev, E& event) const
		{
			Emit(CustomEvent<E>::Key(), event);
		}

		[[nodiscard]] auto PositionAtPoint(Vector2 surfacePoint) const
			-> mtext::TextPosition;
		[[nodiscard]] auto CaretRect(mtext::TextPosition position) const
			-> Rectangle;
		[[nodiscard]] auto TextLayout() const
			-> std::shared_ptr<const mtext::TextLayout>;

	private:
		NodeRef(detail::Node* node, class Surface* surface)
			: _surface(surface), _node(node)
		{
		}

		auto
		_emitImpl(uint32_t id, const std::type_info& type, void* event) const
			-> void;

		detail::NodeId _id = 0;
		class Surface* _surface = nullptr;
		detail::Node* _node = nullptr;
		friend struct detail::Node;
		friend struct Element;
		friend class Surface;
	};
}
