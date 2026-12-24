#include "input/Scroll.h"
#include "core/Context.h"
#include "core/Node.h"
#include "core/Surface.h"
#include "style/ComputedStyle.h"
#include "utils/ScopedProfiler.h"
#include "yoga/YGNodeLayout.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace mocca::detail
{
	constexpr float ScrollKeyPageFactor = 8.0F;
	constexpr float ScrollKeyToEnd = 1.0e7F;

	auto scrollKeyDelta(KeyCode code, float step) -> std::optional<Vector2>
	{
		switch (code)
		{
		case KeyCode::Up:
			return Vector2{.X = 0.0F, .Y = -step};
		case KeyCode::Down:
			return Vector2{.X = 0.0F, .Y = step};
		case KeyCode::Left:
			return Vector2{.X = -step, .Y = 0.0F};
		case KeyCode::Right:
			return Vector2{.X = step, .Y = 0.0F};
		case KeyCode::PageUp:
			return Vector2{.X = 0.0F, .Y = -step * ScrollKeyPageFactor};
		case KeyCode::PageDown:
			return Vector2{.X = 0.0F, .Y = step * ScrollKeyPageFactor};
		case KeyCode::Home:
			return Vector2{.X = 0.0F, .Y = -ScrollKeyToEnd};
		case KeyCode::End:
			return Vector2{.X = 0.0F, .Y = ScrollKeyToEnd};
		default:
			return std::nullopt;
		}
	}
	auto findScrollableAncestor(Node* node) -> Node*
	{
		mc_profileFunction();

		for (Node* n = node; n != nullptr; n = n->Parent)
		{
			if (n->IsBox() &&
				n->ResolveStyle().Get<styles::StyleProperty::Overflow>() ==
					styles::OverflowType::Scroll)
			{
				return n;
			}
		}
		return nullptr;
	}

	auto scrollMetrics(const Node* n) -> ScrollEvent
	{
		mc_profileFunction();

		ScrollEvent ev{};
		if (n == nullptr || n->YogaNode == nullptr)
		{
			return ev;
		}

		ev.OffsetX = n->ScrollOffset.X;
		ev.OffsetY = n->ScrollOffset.Y;
		ev.ViewportWidth = YGNodeLayoutGetWidth(n->YogaNode);
		ev.ViewportHeight = YGNodeLayoutGetHeight(n->YogaNode);

		float insetLeft = YGNodeLayoutGetPadding(n->YogaNode, YGEdgeLeft) +
						  YGNodeLayoutGetBorder(n->YogaNode, YGEdgeLeft);
		float insetRight = YGNodeLayoutGetPadding(n->YogaNode, YGEdgeRight) +
						   YGNodeLayoutGetBorder(n->YogaNode, YGEdgeRight);
		float insetTop = YGNodeLayoutGetPadding(n->YogaNode, YGEdgeTop) +
						 YGNodeLayoutGetBorder(n->YogaNode, YGEdgeTop);
		float insetBottom = YGNodeLayoutGetPadding(n->YogaNode, YGEdgeBottom) +
							YGNodeLayoutGetBorder(n->YogaNode, YGEdgeBottom);

		const Rectangle& content = n->ContentBounds;
		float contentMaxX = content.X + content.Width;
		float contentMaxY = content.Y + content.Height;

		ev.MaxX = std::max(
			0.0F,
			contentMaxX - (n->GetX() + ev.ViewportWidth - insetRight)
		);
		ev.MaxY = std::max(
			0.0F,
			contentMaxY - (n->GetY() + ev.ViewportHeight - insetBottom)
		);
		ev.ViewportWidth -= insetLeft + insetRight;
		ev.ViewportHeight -= insetTop + insetBottom;
		ev.ContentWidth = ev.ViewportWidth + ev.MaxX;
		ev.ContentHeight = ev.ViewportHeight + ev.MaxY;

		return ev;
	}

	void emitScroll(Node* n, Surface* surface, ScrollSource source)
	{
		if (n == nullptr || surface == nullptr)
		{
			return;
		}

		ScrollEvent ev = scrollMetrics(n);
		ev.Source = source;

		if (n->Events != nullptr && n->Events->Has(EventType::Scroll))
		{
			n->Events->Call(events::Scroll, ev);
		}

		surface->RequestRepaint();
		surface->MarkA11yDirty();
	}

	auto
	applyScroll(Node* n, Surface* surface, Vector2 offset, ScrollSource source)
		-> bool
	{
		if (n == nullptr)
		{
			return false;
		}

		ScrollEvent before = scrollMetrics(n);
		Vector2 next{
			.X = std::clamp(offset.X, 0.0F, before.MaxX),
			.Y = std::clamp(offset.Y, 0.0F, before.MaxY),
		};

		if (next == n->ScrollOffset)
		{
			return false;
		}

		n->ScrollOffset = next;
		emitScroll(n, surface, source);
		if (surface != nullptr)
		{
			surface->MarkInViewDirty();
		}
		return true;
	}

	auto computeNodeInView(
		const Node& node,
		Surface* surface,
		const InViewConfig& config
	) -> bool
	{
		if (node.Life != NodeLife::Alive)
		{
			return false;
		}

		Rectangle rect = node.YogaNode != nullptr ? paintedRect(node)
												  : node.SubtreeBounds;
		if (rect.Width <= 0.0F || rect.Height <= 0.0F)
		{
			return false;
		}

		Rectangle visible = rect;
		if (surface != nullptr)
		{
			SurfaceDesc desc = surface->GetDescriptor();
			const EdgeSizes& margin = config.RootMargin;
			Rectangle viewport{
				.X = -margin.Left,
				.Y = -margin.Top,
				.Width = desc.Width + margin.Left + margin.Right,
				.Height = desc.Height + margin.Top + margin.Bottom,
			};
			visible = visible.Intersect(viewport);
		}
		for (const Node* parent = node.Parent; parent != nullptr;
			 parent = parent->Parent)
		{
			if (!parent->IsBox() || parent->YogaNode == nullptr)
			{
				continue;
			}
			auto overflow =
				parent->ResolveStyle().Get<styles::StyleProperty::Overflow>();
			if (overflow == styles::OverflowType::Hidden ||
				overflow == styles::OverflowType::Scroll)
			{
				visible = visible.Intersect(paintedRect(*parent));
			}
		}

		if (visible.Width <= 0.0F || visible.Height <= 0.0F)
		{
			return false;
		}
		float area = rect.Width * rect.Height;
		float visibleArea = visible.Width * visible.Height;
		float fraction = area > 0.0F ? visibleArea / area : 0.0F;
		return fraction > 0.0F && fraction >= config.Threshold;
	}

	auto paintedRect(const Node& node) -> Rectangle
	{
		Rectangle rect{
			.X = node.GetX(),
			.Y = node.GetY(),
			.Width = YGNodeLayoutGetWidth(node.YogaNode),
			.Height = YGNodeLayoutGetHeight(node.YogaNode),
		};

		for (auto* parent = node.Parent; parent != nullptr;
			 parent = parent->Parent)
		{
			if (parent->IsBox() &&
				parent->ResolveStyle().Get<styles::StyleProperty::Overflow>() ==
					styles::OverflowType::Scroll)
			{
				rect.X -= parent->ScrollOffset.X;
				rect.Y -= parent->ScrollOffset.Y;
			}
		}

		return rect;
	}

	auto contentRect(const Node& node) -> Rectangle
	{
		return contentRect(node, paintedRect(node));
	}

	auto contentRect(const Node& node, const Rectangle& borderBox) -> Rectangle
	{
		if (node.YogaNode == nullptr)
		{
			return borderBox;
		}

		const float left = YGNodeLayoutGetPadding(node.YogaNode, YGEdgeLeft) +
						   YGNodeLayoutGetBorder(node.YogaNode, YGEdgeLeft);
		const float right = YGNodeLayoutGetPadding(node.YogaNode, YGEdgeRight) +
							YGNodeLayoutGetBorder(node.YogaNode, YGEdgeRight);
		const float top = YGNodeLayoutGetPadding(node.YogaNode, YGEdgeTop) +
						  YGNodeLayoutGetBorder(node.YogaNode, YGEdgeTop);
		const float bottom =
			YGNodeLayoutGetPadding(node.YogaNode, YGEdgeBottom) +
			YGNodeLayoutGetBorder(node.YogaNode, YGEdgeBottom);

		return {
			.X = borderBox.X + left,
			.Y = borderBox.Y + top,
			.Width = std::max(0.0F, borderBox.Width - left - right),
			.Height = std::max(0.0F, borderBox.Height - top - bottom),
		};
	}

	void scrollRectIntoView(Node* node, Surface* surface, Rectangle target)
	{
		if (node == nullptr || surface == nullptr)
		{
			return;
		}

		std::vector<Node*> scrollables;
		for (auto* parent = node->Parent; parent != nullptr;
			 parent = parent->Parent)
		{
			if (parent->IsBox() &&
				parent->ResolveStyle().Get<styles::StyleProperty::Overflow>() ==
					styles::OverflowType::Scroll)
			{
				scrollables.push_back(parent);
			}
		}

		bool changed = false;
		for (auto* scrollable : scrollables)
		{
			Rectangle viewport = contentRect(*scrollable);

			ScrollEvent metrics = scrollMetrics(scrollable);
			float maxSx = metrics.MaxX;
			float maxSy = metrics.MaxY;

			float sx = scrollable->ScrollOffset.X;
			float sy = scrollable->ScrollOffset.Y;

			float cx = target.X - viewport.X + sx;
			float cy = target.Y - viewport.Y + sy;

			if (cx < sx)
			{
				sx = cx;
			}
			else if (cx + target.Width > sx + viewport.Width)
			{
				sx = cx + target.Width - viewport.Width;
			}

			if (cy < sy)
			{
				sy = cy;
			}
			else if (cy + target.Height > sy + viewport.Height)
			{
				sy = cy + target.Height - viewport.Height;
			}

			sx = std::round(std::clamp(sx, 0.0F, maxSx));
			sy = std::round(std::clamp(sy, 0.0F, maxSy));

			float dx = sx - scrollable->ScrollOffset.X;
			float dy = sy - scrollable->ScrollOffset.Y;

			if (dx == 0.0F && dy == 0.0F)
			{
				continue;
			}

			applyScroll(
				scrollable,
				surface,
				{.X = sx, .Y = sy},
				ScrollSource::Keyboard
			);
			target.X -= dx;
			target.Y -= dy;
			changed = true;
		}

		if (changed)
		{
			surface->MarkDirty();
			surface->MarkA11yDirty();
		}
	}

	auto reclampScrollOffsets(Node* n) -> void
	{
		if (n == nullptr)
		{
			return;
		}

		if (n->IsBox() &&
			n->ResolveStyle().Get<styles::StyleProperty::Overflow>() ==
				styles::OverflowType::Scroll &&
			n->YogaNode != nullptr)
		{
			ScrollEvent metrics = scrollMetrics(n);

			n->ScrollOffset.X =
				std::clamp(n->ScrollOffset.X, 0.0F, metrics.MaxX);
			n->ScrollOffset.Y =
				std::clamp(n->ScrollOffset.Y, 0.0F, metrics.MaxY);
		}

		for (auto& c : n->Children)
		{
			reclampScrollOffsets(c.get());
		}
	}
}
