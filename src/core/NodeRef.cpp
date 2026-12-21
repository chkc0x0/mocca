#include "core/NodeRef.h"
#include "core/Context.h"
#include "core/Node.h"
#include "core/Surface.h"
#include "input/Scroll.h"
#include "style/ComputedStyle.h"
#include "text/TextGeometry.h"
#include "text/TextLayout.h"
#include "text/TextLayoutBuilder.h"
#include "yoga/YGNodeLayout.h"
#include <algorithm>

namespace mocca
{
	auto findNode(detail::NodeId id, Surface* surface) -> detail::Node*
	{
		if (surface == nullptr || id == 0)
		{
			return nullptr;
		}

		return detail::Node::FindNodeById(surface->Tree(), id);
	}

	auto subtreeContainsId(const detail::Node* node, detail::NodeId id) -> bool
	{
		if (node == nullptr)
		{
			return false;
		}

		if (node->Id == id)
		{
			return true;
		}

		for (const auto& child : node->Children)
		{
			if (subtreeContainsId(child.get(), id))
			{
				return true;
			}
		}

		return false;
	}

	auto textLayoutFor(const detail::Node& node)
		-> std::shared_ptr<const mtext::TextLayout>
	{
		const auto& text = std::get<TextElement>(node.Kind);
		return mtext::detail::TextLayoutBuilder::ResolveTextLayout(
			node.ResolveStyle(),
			text.Content,
			detail::contentRect(node).Width,
			true
		);
	}

	auto NodeRef::Valid() const -> bool
	{
		return findNode(_id, _surface) != nullptr;
	}

	auto NodeRef::Id() const -> detail::NodeId
	{
		return _id;
	}

	auto findGhost(detail::NodeId id, Surface* surface) -> detail::Node*
	{
		if (surface == nullptr || id == 0)
		{
			return nullptr;
		}

		auto* ctx = useContext();
		if (ctx == nullptr)
		{
			return nullptr;
		}

		auto* node = ctx->FindNodeById(id);
		if (node == nullptr || node->Surface != surface)
		{
			return nullptr;
		}

		return node;
	}

	auto NodeRef::IsZombie() const -> bool
	{
		auto* node = findGhost(_id, _surface);
		return node != nullptr && node->IsZombie();
	}

	void NodeRef::ReleaseZombie()
	{
		if (auto* node = findGhost(_id, _surface);
			node != nullptr && node->IsZombie())
		{
			node->ReleaseZombie();
		}
	}

	void NodeRef::Revive()
	{
		if (auto* node = findGhost(_id, _surface);
			node != nullptr && node->IsZombie())
		{
			node->Revive();
		}
	}

	auto NodeRef::Surface() -> class Surface*
	{
		return _surface;
	}

	auto NodeRef::FromNode(detail::Node* node) -> NodeRef
	{
		if (node == nullptr)
		{
			return NodeRef{};
		}

		NodeRef ref{node, node->Surface};
		ref._id = node->Id;
		return ref;
	}

	auto NodeRef::ElementId() const -> std::string_view
	{
		const auto* node = findNode(_id, _surface);
		return (node == nullptr) ? std::string_view{}
								 : std::string_view{node->ElementId};
	}

	auto NodeRef::Classes() const -> std::string_view
	{
		const auto* node = findNode(_id, _surface);
		return (node == nullptr) ? std::string_view{}
								 : std::string_view{node->Classes};
	}

	auto NodeRef::HasClass(std::string_view name) const -> bool
	{
		const auto* node = findNode(_id, _surface);
		return node != nullptr && node->HasClass(name);
	}

	auto NodeRef::HasState(std::string_view name) const -> bool
	{
		const auto* node = findNode(_id, _surface);
		return node != nullptr && node->HasState(name);
	}

	void NodeRef::SetState(std::string_view name, bool on)
	{
		if (auto* node = findNode(_id, _surface); node != nullptr)
		{
			node->SetState(name, on);
		}
	}

	void NodeRef::SetState(ElementState state, bool on)
	{
		if (auto* node = findNode(_id, _surface); node != nullptr)
		{
			node->SetState(state, on);
		}
	}

	auto NodeRef::Matches(const Selector& selector) const -> bool
	{
		const auto* node = findNode(_id, _surface);
		return node != nullptr && node->Matches(selector);
	}

	auto NodeRef::Closest(const Selector& selector) const -> NodeRef
	{
		auto* node = findNode(_id, _surface);
		return FromNode(node == nullptr ? nullptr : node->Closest(selector));
	}

	auto NodeRef::QuerySelector(const Selector& selector) const -> NodeRef
	{
		auto* node = findNode(_id, _surface);
		return FromNode(
			node == nullptr ? nullptr : node->QuerySelector(selector)
		);
	}

	auto NodeRef::QuerySelectorAll(const Selector& selector) const
		-> std::vector<NodeRef>
	{
		std::vector<NodeRef> out;
		auto* node = findNode(_id, _surface);
		if (node == nullptr)
		{
			return out;
		}

		for (auto* match : node->QuerySelectorAll(selector))
		{
			out.push_back(FromNode(match));
		}

		return out;
	}

	auto NodeRef::Rect() const -> Rectangle
	{
		auto* node = findNode(_id, _surface);
		if (node == nullptr)
		{
			return {};
		}

		return detail::paintedRect(*node);
	}

	auto NodeRef::LayoutRect() const -> Rectangle
	{
		auto* node = findNode(_id, _surface);
		if (node == nullptr)
		{
			return {};
		}

		return {
			.X = node->GetX(),
			.Y = node->GetY(),
			.Width = YGNodeLayoutGetWidth(node->YogaNode),
			.Height = YGNodeLayoutGetHeight(node->YogaNode),
		};
	}

	void NodeRef::Focus(FocusReason reason)
	{
		if (_surface != nullptr)
		{
			_surface->FocusNode(_id, reason);
		}
	}

	void NodeRef::Blur()
	{
		if (IsFocused() && _surface != nullptr)
		{
			_surface->ClearFocus();
		}
	}

	auto NodeRef::IsFocused() const -> bool
	{
		if (_surface == nullptr)
		{
			return false;
		}

		auto focusedId = _surface->GetEffectiveFocus();
		if (focusedId == 0)
		{
			return false;
		}

		if (_surface->Tree() == nullptr)
		{
			return subtreeContainsId(_node, focusedId);
		}

		auto* focused = findNode(focusedId, _surface);

		for (auto* n = focused; n != nullptr; n = n->Parent)
		{
			if (n->Id == _id)
			{
				return true;
			}
		}

		return false;
	}

	auto NodeRef::IsFocusVisible() const -> bool
	{
		if (!IsFocused() || _surface == nullptr)
		{
			return false;
		}

		return _surface->GetLastInputSource() != InputSource::Pointer;
	}

	auto NodeRef::_emitImpl(
		uint32_t id,
		const std::type_info& type,
		void* event
	) const -> void
	{
		auto* node = findNode(_id, _surface);
		if (node != nullptr && node->Events != nullptr)
		{
			node->Events->_callRaw(id, type, event);
		}
	}

	auto addTransitionListener(
		mocca::detail::Node* node,
		EventType type,
		styles::StyleProperty prop,
		std::function<void(const TransitionComplete&)> cb
	) -> void
	{
		if (node == nullptr || !cb)
		{
			return;
		}
		node->TransitionListeners.push_back(
			mocca::detail::Node::TransitionListener{
				.Type = type,
				.Property = prop,
				.Callback = std::move(cb),
			}
		);
	}

	void NodeRef::OnTransitionBegin(
		styles::StyleProperty prop,
		std::function<void(const TransitionComplete&)> cb
	) const
	{
		addTransitionListener(
			findNode(_id, _surface),
			EventType::TransitionBegin,
			prop,
			std::move(cb)
		);
	}

	void NodeRef::OnTransitionEnd(
		styles::StyleProperty prop,
		std::function<void(const TransitionComplete&)> cb
	) const
	{
		addTransitionListener(
			findNode(_id, _surface),
			EventType::TransitionComplete,
			prop,
			std::move(cb)
		);
	}

	void NodeRef::OnTransitionCancel(
		styles::StyleProperty prop,
		std::function<void(const TransitionComplete&)> cb
	) const
	{
		addTransitionListener(
			findNode(_id, _surface),
			EventType::TransitionCancel,
			prop,
			std::move(cb)
		);
	}

	void NodeRef::ScrollIntoView()
	{
		ScrollRectIntoView(Rect());
	}

	void NodeRef::ScrollRectIntoView(Rectangle target)
	{
		auto* node = findNode(_id, _surface);
		if (node == nullptr)
		{
			return;
		}

		detail::scrollRectIntoView(node, _surface, target);
	}

	auto NodeRef::ScrollOffset() const -> Vector2
	{
		auto* node = findNode(_id, _surface);
		return node != nullptr ? node->ScrollOffset : Vector2{};
	}

	auto NodeRef::ScrollExtent() const -> Vector2
	{
		auto* node = findNode(_id, _surface);
		if (node == nullptr)
		{
			return {};
		}

		auto ev = detail::scrollMetrics(node);
		return {.X = ev.MaxX, .Y = ev.MaxY};
	}

	void NodeRef::ScrollTo(Vector2 offset)
	{
		auto* node = findNode(_id, _surface);
		if (node == nullptr)
		{
			return;
		}

		detail::applyScroll(node, _surface, offset, ScrollSource::Programmatic);
	}

	void NodeRef::ScrollBy(Vector2 delta)
	{
		Vector2 current = ScrollOffset();
		ScrollTo({.X = current.X + delta.X, .Y = current.Y + delta.Y});
	}

	auto NodeRef::PositionAtPoint(Vector2 surfacePoint) const
		-> mtext::TextPosition
	{
		auto* node = findNode(_id, _surface);
		if (node == nullptr || !node->IsText())
		{
			return {};
		}

		auto layout = textLayoutFor(*node);
		Rectangle rect = detail::contentRect(*node);

		return mtext::TextGeometry::PositionAtPoint(
			*layout,
			{.X = surfacePoint.X - rect.X, .Y = surfacePoint.Y - rect.Y},
			rect.Width,
			node->ResolveStyle().Get<styles::StyleProperty::TextAlign>()
		);
	}

	auto NodeRef::CaretRect(mtext::TextPosition position) const -> Rectangle
	{
		auto* node = findNode(_id, _surface);
		if (node == nullptr || !node->IsText())
		{
			return {};
		}

		auto layout = textLayoutFor(*node);
		Rectangle rect = detail::contentRect(*node);
		auto caret = mtext::TextGeometry::CaretAt(
			*layout,
			position,
			rect.Width,
			node->ResolveStyle().Get<styles::StyleProperty::TextAlign>()
		);

		return Rectangle{
			.X = std::round(rect.X + caret.X),
			.Y = std::round(rect.Y + caret.Y),
			.Width = 1.0F,
			.Height = std::round(caret.Height),
		};
	}

	auto NodeRef::TextLayout() const -> std::shared_ptr<const mtext::TextLayout>
	{
		auto* node = findNode(_id, _surface);
		if (node == nullptr || !node->IsText())
		{
			return nullptr;
		}

		return textLayoutFor(*node);
	}
}
