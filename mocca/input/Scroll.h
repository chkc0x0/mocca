#pragma once
#include "core/InView.h"
#include "input/InputTypes.h"
#include "utils/Math.h"
#include <optional>

namespace mocca
{
	class Surface;
}

namespace mocca::detail
{
	struct Node;

	auto findScrollableAncestor(Node* node) -> Node*;

	auto contentExtent(const Node* n, float& maxX, float& maxY) -> void;
	auto reclampScrollOffsets(Node* n) -> void;

	[[nodiscard]] auto scrollMetrics(const Node* n) -> ScrollEvent;

	auto applyScroll(
		Node* n,
		Surface* surface,
		Vector2 offset,
		ScrollSource source = ScrollSource::Programmatic
	) -> bool;

	void emitScroll(Node* n, Surface* surface, ScrollSource source);

	[[nodiscard]] auto scrollKeyDelta(KeyCode code, float step)
		-> std::optional<Vector2>;

	auto computeNodeInView(
		const Node& node,
		Surface* surface,
		const InViewConfig& config
	) -> bool;

	auto paintedRect(const Node& node) -> Rectangle;
	auto contentRect(const Node& node) -> Rectangle;
	auto contentRect(const Node& node, const Rectangle& borderBox) -> Rectangle;
	void scrollRectIntoView(Node* node, Surface* surface, Rectangle target);
}
