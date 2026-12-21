#include "core/Node.h"
#include "core/Application.h"
#include "anim/Interpolate.h"
#include "core/ElementEvents.h"
#include "core/HookStore.h"
#include "core/NodeRef.h"
#include "core/Part.h"
#include "input/Scroll.h"
#include "style/StyleBuilder.h"
#include "style/StyleProperty.h"
#include "text/Measure.h"
#include "text/TextGeometry.h"
#include "text/TextLayout.h"
#include "text/TextLayoutBuilder.h"
#include "style/StyleApply.h"
#include "style/StyleStore.h"
#include "style/PaintApply.h"
#include "style/StyleHelpers.h"
#include "utils/ScopedProfiler.h"
#include "yoga/YGNode.h"
#include "yoga/YGNodeLayout.h"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <optional>
#include <ranges>
#include <vector>
#include "core/Application.h"
#include "core/Context.h"
#include "core/Surface.h"
#include "core/Timer.h"
#include <numbers>

namespace mocca::detail
{
	mc_api std::atomic<NodeId> nextNodeId{1};

	auto sameComponentType(const Node& node, const Element& element) -> bool;

	Node::Node() = default;

	Node::~Node()
	{
		useContext()->_nodes.erase(Id);

		auto& store = styles::detail::styleStore();
		store.Release(Style);

		for (auto& [Key, state] : PartTransitions)
		{
			store.Release(state.Current);
		}

		if (YogaNode != nullptr)
		{
			YGNodeFree(YogaNode);
		}
	}

	auto Node::ResolveStyle() const -> const styles::ComputedStyle&
	{
		return styles::detail::styleStore().Resolve(Style);
	}

	static void CollectFlatYogaChildren(Node& node, std::vector<YGNodeRef>& out)
	{
		for (auto& child : node.Children)
		{
			if (!child)
			{
				continue;
			}

			if (child->IsTransparent())
			{
				CollectFlatYogaChildren(*child, out);
			}
			else
			{
				out.push_back(child->YogaNode);
			}
		}
	}

	[[nodiscard]] auto Node::NodeKind() const -> std::string_view
	{
		if (IsBox())
		{
			return "box";
		}
		if (IsText())
		{
			return "text";
		}
		if (IsComponent())
		{
			return std::get<ComponentElement>(Kind).Name;
		}
		if (IsFragment())
		{
			return "fragment";
		}
		if (IsPath())
		{
			return "path";
		}

		return "unknown";
	}
	void Node::SyncYogaChildren()
	{
		mc_profileFunction();

		if (!SubtreeGeometryDirty)
		{
			return;
		}

		if (YogaNode != nullptr)
		{
			if (YogaDirty)
			{
				ApplyLayoutStyles();
				YogaDirty = false;
			}

			if (ChildrenDirty)
			{
				auto expected = std::vector<YGNodeRef>{};
				CollectFlatYogaChildren(*this, expected);

				size_t have = YGNodeGetChildCount(YogaNode);
				size_t keep = 0;
				while (keep < have && keep < expected.size() &&
					   YGNodeGetChild(YogaNode, keep) == expected[keep])
				{
					++keep;
				}

				while (YGNodeGetChildCount(YogaNode) > keep)
				{
					YGNodeRemoveChild(YogaNode, YGNodeGetChild(YogaNode, keep));
				}

				for (size_t i = keep; i < expected.size(); ++i)
				{
					YGNodeInsertChild(YogaNode, expected[i], i);
				}

				ChildrenDirty = false;
			}
		}

		for (auto& child : Children)
		{
			if (child && child->SubtreeGeometryDirty)
			{
				child->SyncYogaChildren();
			}
		}
	}

	void Node::BuildYogaTree()
	{
		SyncYogaChildren();
	}

	static auto ResolveTransformLength(
		const styles::Length& value,
		float basis,
		float emBasis
	) -> float
	{
		switch (value.Unit)
		{
		case styles::LengthUnit::Percent:
			return value.Value / 100.0F * basis;
		case styles::LengthUnit::Em:
			return value.Value * emBasis;
		case styles::LengthUnit::Rem:
			return value.Value * styles::RootFontSize;
		case styles::LengthUnit::Pixels:
			break;
		}

		return value.Value;
	}

	static auto ComputeNodeTransform(const Node& node, const Rectangle& box)
		-> gfx::Matrix
	{
		if (node.IsTransparent())
		{
			return gfx::Matrix::Identity();
		}

		bool hasFlip = node.Flip.Offset.X != 0.0F || node.Flip.Offset.Y != 0.0F;
		const auto& style = node.ResolveStyle();
		const auto& transform = style.Transform;
		if (transform.Translate == styles::Vector2Length{} &&
			transform.Scale == Vector2{.X = 1.0F, .Y = 1.0F} &&
			transform.Rotate == 0.0F)
		{
			if (!hasFlip)
			{
				return gfx::Matrix::Identity();
			}
			return gfx::Matrix::Translate(
				node.Flip.Offset.X,
				node.Flip.Offset.Y
			);
		}

		float emBasis = style.Inherited.FontSize.Value;
		auto resolveX = [&](const styles::Length& value) -> float
		{ return ResolveTransformLength(value, box.Width, emBasis); };
		auto resolveY = [&](const styles::Length& value) -> float
		{ return ResolveTransformLength(value, box.Height, emBasis); };

		float originX = resolveX(transform.TransformOrigin.X);
		float originY = resolveY(transform.TransformOrigin.Y);

		auto translate = gfx::Matrix::Translate(
			resolveX(transform.Translate.X),
			resolveY(transform.Translate.Y)
		);
		auto rotate = gfx::Matrix::Rotate(transform.Rotate);
		auto scale = gfx::Matrix::Scale(transform.Scale.X, transform.Scale.Y);

		gfx::Matrix core = gfx::Matrix::Identity();
		switch (transform.TransformOrder)
		{
		case styles::TransformOrderType::TRS:
			core = gfx::Matrix::Concat(
				translate,
				gfx::Matrix::Concat(rotate, scale)
			);
			break;
		case styles::TransformOrderType::TSR:
			core = gfx::Matrix::Concat(
				translate,
				gfx::Matrix::Concat(scale, rotate)
			);
			break;
		case styles::TransformOrderType::RTS:
			core = gfx::Matrix::Concat(
				rotate,
				gfx::Matrix::Concat(translate, scale)
			);
			break;
		case styles::TransformOrderType::RST:
			core = gfx::Matrix::Concat(
				rotate,
				gfx::Matrix::Concat(scale, translate)
			);
			break;
		case styles::TransformOrderType::STR:
			core = gfx::Matrix::Concat(
				scale,
				gfx::Matrix::Concat(translate, rotate)
			);
			break;
		case styles::TransformOrderType::SRT:
			core = gfx::Matrix::Concat(
				scale,
				gfx::Matrix::Concat(rotate, translate)
			);
			break;
		}

		auto localTransform = gfx::Matrix::Concat(
			gfx::Matrix::Translate(originX, originY),
			gfx::Matrix::Concat(
				core,
				gfx::Matrix::Translate(-originX, -originY)
			)
		);

		gfx::Matrix result = gfx::Matrix::Concat(
			gfx::Matrix::Translate(box.X, box.Y),
			gfx::Matrix::Concat(
				localTransform,
				gfx::Matrix::Translate(-box.X, -box.Y)
			)
		);
		if (hasFlip)
		{
			result = gfx::Matrix::Concat(
				gfx::Matrix::Translate(node.Flip.Offset.X, node.Flip.Offset.Y),
				result
			);
		}
		return result;
	}

	static auto AccumulateSubtreeBounds(
		Node& n,
		float parentX,
		float parentY,
		bool inherited = false
	) -> Rectangle
	{
		float relX = 0.0F;
		float relY = 0.0F;
		if (n.YogaNode != nullptr)
		{
			relX = YGNodeLayoutGetLeft(n.YogaNode);
			relY = YGNodeLayoutGetTop(n.YogaNode);
		}
		n.RelPos = {.X = relX, .Y = relY};

		float x = parentX + relX;
		float y = parentY + relY;

		float w = n.YogaNode != nullptr ? YGNodeLayoutGetWidth(n.YogaNode)
										: 0.0F;
		float h = n.YogaNode != nullptr ? YGNodeLayoutGetHeight(n.YogaNode)
										: 0.0F;

		bool moved = x != n.LayoutPos.X || y != n.LayoutPos.Y ||
					 w != n.LayoutSize.X || h != n.LayoutSize.Y;

		bool refresh = inherited || n.SubtreeGeometryDirty;

		if (!moved && !refresh)
		{
			return n.SubtreeBounds;
		}

		n.LayoutPos = {.X = x, .Y = y};
		n.LayoutSize = {.X = w, .Y = h};

		Rectangle rect{.X = x, .Y = y, .Width = w, .Height = h};

		gfx::Matrix transform = ComputeNodeTransform(n, rect);
		Rectangle bounds = transform.MapRect(rect);

		for (auto& child : n.Children)
		{
			if (child == nullptr)
			{
				continue;
			}

			Rectangle childBounds =
				(moved || refresh)
					? AccumulateSubtreeBounds(*child, x, y, refresh)
					: child->SubtreeBounds;
			bounds = bounds.Union(transform.MapRect(childBounds));
		}

		n.SubtreeBounds = bounds;
		n.SubtreeGeometryDirty = false;
		return bounds;
	}

	void Node::UpdateSubtreeBounds()
	{
		mc_profileFunction();
		AccumulateSubtreeBounds(*this, 0.0F, 0.0F);
	}

	void Node::RequestZombie()
	{
		for (Node* n = this; n != nullptr && !n->SubtreeWantsZombie;
			 n = n->Parent)
		{
			n->SubtreeWantsZombie = true;
		}
	}

	void Node::AddZombieHold(int count)
	{
		Holds += count;
	}

	auto Node::ZombieHolds() const -> int
	{
		return Holds;
	}

	void Node::ReleaseZombie()
	{
		if (Ghosts == nullptr)
		{
			return;
		}

		Holds = 0;
		Ghosts->Deadline = 0.0;
		Ghosts->Retired = true;

		if (Surface != nullptr)
		{
			Surface->MarkDirty();
			Surface->RequestRepaint();
		}
	}

	void Node::SetZombieDeadline(double atMs)
	{
		if (Ghosts != nullptr)
		{
			Ghosts->Deadline = atMs;
		}
	}

	void Node::DetachChild(std::unique_ptr<Node> child)
	{
		if (child == nullptr)
		{
			return;
		}

		auto* ctx = useContext();
		auto* surface = child->Surface;
		bool exits = surface != nullptr &&
					 surface->GetState() == SurfaceState::Alive &&
					 surface->ZombieExitsEnabled();

		bool wanted = exits && child->SubtreeWantsZombie;

		if (exits && !wanted && surface->HasZombieRules())
		{
			child->SetState(ElementState::Zombie);
			wanted = surface->ZombieRuleMatches(*child);
			if (!wanted)
			{
				child->SetState(ElementState::Zombie, false);
			}
		}

		if (!wanted)
		{
			if (ctx != nullptr)
			{
				ctx->_store->RemoveComponent(child.get());
			}
			return;
		}

		Node* parent = child->Parent;

		child->Life = NodeLife::Zombie;
		child->Flip = {};
		child->Ghosts = std::make_unique<ZombieData>();
		child->Ghosts->Offset = {
			.X = child->YogaNode != nullptr
					 ? YGNodeLayoutGetLeft(child->YogaNode)
					 : child->LayoutPos.X,
			.Y = child->YogaNode != nullptr
					 ? YGNodeLayoutGetTop(child->YogaNode)
					 : child->LayoutPos.Y,
		};
		child->Ghosts->Size = {
			.X = child->YogaNode != nullptr
					 ? YGNodeLayoutGetWidth(child->YogaNode)
					 : child->SubtreeBounds.Width,
			.Y = child->YogaNode != nullptr
					 ? YGNodeLayoutGetHeight(child->YogaNode)
					 : child->SubtreeBounds.Height,
		};
		child->Ghosts->Index = parent != nullptr ? parent->Children.size() : 0;
		child->SetState(ElementState::Zombie);

		if (ctx != nullptr)
		{
			ctx->_store->CancelAsync(child.get());
		}

		if (double exitMs = surface->ZombieExitTimeoutMs(); exitMs > 0.0)
		{
			child->Ghosts->Deadline = useContext()->TimeMs() + exitMs;

			auto id = child->Id;
			setTimeout(
				exitMs,
				[id]() -> void
				{
					auto* nodeCtx = useContext();
					if (nodeCtx == nullptr)
					{
						return;
					}

					if (auto* node = nodeCtx->FindNodeById(id);
						node != nullptr && node->IsZombie())
					{
						node->ReleaseZombie();
					}
				}
			);
		}

		surface->ReleaseSubtreeInteraction(*child);

		if (parent == nullptr)
		{
			surface->RegisterZombieRoot(std::move(child));
			return;
		}

		if (parent->Ghosts == nullptr)
		{
			parent->Ghosts = std::make_unique<ZombieData>();
		}

		parent->Ghosts->Children.push_back(std::move(child));
		surface->RegisterGhostHost(parent);
	}

	auto Node::TickGhost(
		double nowMs,
		double dt,
		const styles::ComputedStyle& parentStyle
	) -> bool
	{
		if (Ghosts == nullptr)
		{
			return false;
		}

		bool ghost = Life == NodeLife::Zombie;

		if (ghost)
		{

			if (!Ghosts->ClosingRendered || Holds > 0 || !Transitions.empty() ||
				!PartTransitions.empty())
			{
				RenderClosingFrame();
			}

			Ghosts->ClosingRendered = true;

			ComputeStyle(parentStyle, dt, 0);
		}

		const styles::ComputedStyle& childParent = ghost ? ResolveStyle()
														 : parentStyle;

		std::erase_if(
			Ghosts->Children,
			[nowMs, dt, &childParent](std::unique_ptr<Node>& g) -> bool
			{
				if (g == nullptr)
				{
					return true;
				}

				if (!g->TickGhost(nowMs, dt, childParent))
				{
					return false;
				}

				g->KillZombie();
				return true;
			}
		);

		if (!ghost)
		{
			if (Ghosts->Children.empty())
			{
				Ghosts.reset();
			}
			return false;
		}

		bool quiet = Holds <= 0 && Transitions.empty() &&
					 PartTransitions.empty();
		bool expired = Ghosts->Deadline > 0.0 && nowMs >= Ghosts->Deadline;

		return Ghosts->Retired || quiet || expired;
	}

	void Node::RenderClosingFrame()
	{
		if (IsComponent())
		{
			const auto& comp = std::get<ComponentElement>(Kind);

			Element produced = Element::Render(comp.Fn, comp.Props, Id);
			std::span<const Element> kids{&produced, 1};
			Children = ReconcileChildren(std::move(Children), kids, this);
			return;
		}

		for (auto& child : Children)
		{
			if (child != nullptr)
			{
				child->RenderClosingFrame();
			}
		}
	}

	void Node::_reviveFromGhost()
	{
		Life = NodeLife::Alive;
		Ghosts.reset();
		States &= ~stateMask(ElementState::Zombie);
		if (InView)
		{
			InViewTracked = false;
			InViewVisible = false;
			if (Surface != nullptr)
			{
				Surface->TrackInView(this);
				Surface->MarkInViewDirty();
			}
		}

		YogaDirty = true;
		StyleDirty = true;
		DecoDirty = true;
		MarkStyleUp();
		MarkGeometryUp();

		if (auto* ctx = useContext(); ctx != nullptr)
		{
			ctx->_store->RunRevivers(this);
		}

		if (Surface != nullptr)
		{
			Surface->MarkStyleSheetsStale(Id);
			Surface->MarkDirty();
			Surface->RequestRepaint();
		}
	}

	auto Node::ReviveChild(Node* parent, const Element& element)
		-> std::unique_ptr<Node>
	{
		if (parent == nullptr || parent->Ghosts == nullptr ||
			element.Key == mc_keyNone)
		{
			return nullptr;
		}

		std::unique_ptr<Node> found;

		std::erase_if(
			parent->Ghosts->Children,
			[&element, &found](std::unique_ptr<Node>& ghost) -> bool
			{
				if (ghost == nullptr || ghost->Key != element.Key)
				{
					return false;
				}

				if (ghost->Kind.index() != element.Node.index() ||
					!sameComponentType(*ghost, element))
				{
					return false;
				}

				found = std::move(ghost);
				return true;
			}
		);

		if (found != nullptr)
		{
			found->_reviveFromGhost();
			found->Parent = parent;
		}

		return found;
	}

	void Node::Revive()
	{
		if (Life != NodeLife::Zombie)
		{
			return;
		}

		Node* parent = Parent;
		if (parent == nullptr || parent->Ghosts == nullptr)
		{
			return;
		}

		std::unique_ptr<Node> self;

		std::erase_if(
			parent->Ghosts->Children,
			[this, &self](std::unique_ptr<Node>& ghost) -> bool
			{
				if (ghost.get() != this)
				{
					return false;
				}

				self = std::move(ghost);
				return true;
			}
		);

		if (self == nullptr)
		{
			return;
		}

		std::size_t index = std::min(
			self->Ghosts != nullptr ? self->Ghosts->Index
									: parent->Children.size(),
			parent->Children.size()
		);

		self->_reviveFromGhost();
		parent->Children.insert(
			parent->Children.begin() + static_cast<std::ptrdiff_t>(index),
			std::move(self)
		);
	}

	void Node::KillZombie()
	{
		Life = NodeLife::Dead;

		if (auto* ctx = useContext(); ctx != nullptr)
		{
			ctx->_store->RemoveComponent(this);
		}
	}

	auto accumulateZombieGeometry(Node& n, float parentX, float parentY)
		-> Rectangle
	{
		float x = parentX;
		float y = parentY;
		float w = 0.0F;
		float h = 0.0F;

		if (n.Ghosts != nullptr)
		{
			x += n.Ghosts->Offset.X;
			y += n.Ghosts->Offset.Y;
			w = n.Ghosts->Size.X;
			h = n.Ghosts->Size.Y;
		}
		else if (n.YogaNode != nullptr)
		{
			x += YGNodeLayoutGetLeft(n.YogaNode);
			y += YGNodeLayoutGetTop(n.YogaNode);
			w = YGNodeLayoutGetWidth(n.YogaNode);
			h = YGNodeLayoutGetHeight(n.YogaNode);
		}

		n.LayoutPos = {.X = x, .Y = y};

		Rectangle bounds{.X = x, .Y = y, .Width = w, .Height = h};

		for (auto& child : n.Children)
		{
			if (child != nullptr)
			{
				bounds = bounds.Union(accumulateZombieGeometry(*child, x, y));
			}
		}

		if (n.Ghosts != nullptr)
		{
			for (auto& ghost : n.Ghosts->Children)
			{
				if (ghost != nullptr)
				{
					bounds = bounds.Union(
						accumulateZombieGeometry(*ghost, x, y)
					);
				}
			}
		}

		n.SubtreeBounds = bounds;
		return bounds;
	}

	void Node::ResyncZombieGeometry()
	{
		if (Ghosts == nullptr)
		{
			return;
		}

		float parentX = 0.0F;
		float parentY = 0.0F;
		if (Parent != nullptr)
		{
			parentX = Parent->LayoutPos.X;
			parentY = Parent->LayoutPos.Y;
		}

		accumulateZombieGeometry(*this, parentX, parentY);
	}

	void Node::ApplyLayoutStyles() const
	{
		mc_profileFunction();
		const auto& style = ResolveStyle();
#define mc_styleGroup LayoutSizing

#define mc_styleProperty(name, ...)                                            \
	styles::detail::applying::layout::apply##name(                             \
		YogaNode,                                                              \
		style.mc_styleGroup.name                                               \
	);
		mc_layoutSizingProps
#undef mc_styleGroup
#define mc_styleGroup LayoutSpacing
			mc_layoutSpacingProps
#undef mc_styleGroup
#define mc_styleGroup LayoutFlex
				mc_layoutFlexProps
#undef mc_styleGroup
#define mc_styleGroup LayoutPosition
					mc_layoutPosProps
#undef mc_styleGroup
#define mc_styleGroup Inherited
			mc_layoutPropertiesInh
#undef mc_styleProperty
	}

	static auto CascadeNodeTarget(
		const styles::StyleSet& declared,
		const styles::StyleList& runtime,
		const styles::ComputedStyle& parent
	) -> styles::ComputedStyle
	{
		if (runtime.Empty())
		{
			return styles::ComputedStyle::Cascade(declared, parent);
		}

		styles::StyleList combined;
		for (const auto& entry : declared.Entries())
		{
			combined.Add(entry);
		}
		combined.Add(runtime);
		return styles::ComputedStyle::Cascade(combined.Entries(), parent);
	}

	void Node::ComputeStyle(
		const styles::ComputedStyle& parentComputed,
		double dt,
		uint8_t parentChangedGroups,
		FlipTiming parentFlip
	)
	{
		mc_profileFunction();

		bool needGoal = StyleDirty || !Styled ||
						(DepGroups & parentChangedGroups) != 0;
		bool animating = !Transitions.empty();
		bool flipInheritedChanged = !(parentFlip == InheritedFlip);

		bool hasParts = Parts != nullptr || !PartTransitions.empty() ||
						SubtreeHasParts;
		if (!needGoal && !animating && !SubtreeStyleDirty && !hasParts &&
			!flipInheritedChanged)
		{
			SelfLayoutTransitioning = false;
			ChangedGroups = 0;
			return;
		}

		SelfLayoutTransitioning = false;
		InheritedFlip = parentFlip;

		auto& store = styles::detail::styleStore();

		FlipTiming nextFlip = parentFlip;
		auto resolveFlip =
			[&nextFlip](const styles::ComputedStyle& style) -> void
		{
			uint32_t transitionRef =
				style.Get<styles::StyleProperty::Transition>();
			if (transitionRef == 0)
			{
				return;
			}
			const auto& list = styles::detail::resolveTransition(transitionRef);
			if (auto timing = list.FlipTiming(); timing.has_value())
			{
				nextFlip = FlipTiming{
					.Armed = true,
					.Duration = timing->Duration,
					.Curve = timing->Curve,
				};
			}
		};

		uint8_t changed = 0;

		if (needGoal || animating)
		{
			styles::ComputedStyle target =
				CascadeNodeTarget(Declared, RuntimeStyle, parentComputed);
			resolveFlip(target);

			if (!Styled)
			{
				Style = store.Intern(target);
				Styled = true;
				changed = styles::AllGroups;
			}
			else
			{
				const styles::ComputedStyle& current = store.Resolve(Style);
				changed = styles::ComputedStyle::ChangedGroups(current, target);

				bool hasSpec =
					target.Get<styles::StyleProperty::Transition>() != 0;

				if (changed == 0 && Transitions.empty())
				{
					if (store.IsUnique(Style))
					{
						Style = store.Settle(Style);
					}
				}
				else if (Transitions.empty() && !hasSpec)
				{
					store.Release(Style);
					Style = store.Intern(target);
				}
				else
				{
					if (!store.IsUnique(Style))
					{
						Style = store.MakeUnique(store.Resolve(Style));
					}

					styles::ComputedStyle& live = store.Mut(Style);
					changed |= AdvanceTransitions(live, target, dt);

					if (Transitions.empty())
					{
						Style = store.Settle(Style);
					}
				}
			}
		}
		else if (flipInheritedChanged || SubtreeStyleDirty || hasParts)
		{
			resolveFlip(ResolveStyle());
		}
		FlipCfg = nextFlip;

		ChangedGroups = changed;
		StyleDirty = false;

		if ((changed & styles::DecorationGroups) != 0)
		{
			DecoDirty = true;
		}

		if ((changed & (styles::LayoutGroups | styles::TransformGroupBit)) != 0)
		{
			MarkGeometryUp();
		}

		if ((changed & styles::LayoutGroups) != 0)
		{
			YogaDirty = true;
		}

		if (IsText() && YogaNode != nullptr &&
			(changed & styles::InheritedGroupBit) != 0)
		{
			YGNodeMarkDirty(YogaNode);
		}

		if (Parts != nullptr || !PartTransitions.empty())
		{
			bool anyPartActive = false;
			AdvancePartTransitions(dt, anyPartActive);

			if (anyPartActive)
			{
				if (auto* ctx = useContext(); ctx->_currentSurface != nullptr)
				{
					ctx->_currentSurface->MarkAnimating();
				}
			}
		}

		const styles::ComputedStyle& self = ResolveStyle();
		bool anyChildDirty = false;

		for (auto& child : Children)
		{
			if (!child)
			{
				continue;
			}

			if ((child->DepGroups & changed) == 0 &&
				!child->SubtreeStyleDirty && !child->SubtreeHasParts &&
				child->Parts == nullptr && child->PartTransitions.empty() &&
				child->InheritedFlip == FlipCfg)
			{
				child->ChangedGroups = 0;
				continue;
			}

			child->ComputeStyle(self, dt, changed, FlipCfg);
			anyChildDirty = anyChildDirty || child->SubtreeStyleDirty;
		}

		SubtreeStyleDirty = animating || !Transitions.empty() || anyChildDirty;

		if (!RuntimeWatchers.empty())
		{
			for (auto it = RuntimeWatchers.begin();
				 it != RuntimeWatchers.end();)
			{
				bool keep = (*it) ? (*it)(Transitions) : false;
				if (keep)
				{
					++it;
				}
				else
				{
					it = RuntimeWatchers.erase(it);
				}
			}
		}
	}

	auto findActiveTransition(
		std::vector<ActiveTransition>& transitions,
		styles::StyleProperty prop
	) -> ActiveTransition*
	{
		for (auto& transition : transitions)
		{
			if (transition.Prop == prop)
			{
				return &transition;
			}
		}
		return nullptr;
	}

	void removeActiveTransition(
		std::vector<ActiveTransition>& transitions,
		styles::StyleProperty prop
	)
	{
		std::erase_if(
			transitions,
			[prop](const ActiveTransition& t) -> auto { return t.Prop == prop; }
		);
	}

	auto nextTransitionSequence() -> std::uint64_t
	{
		static std::atomic<std::uint64_t> counter{0};
		return counter.fetch_add(1, std::memory_order_relaxed) + 1;
	}

	struct TransitionEventRecord
	{
		EventType Type = EventType::TransitionComplete;
		TransitionComplete Payload{};
	};

	void emitTransitionEvent(
		std::vector<TransitionEventRecord>* events,
		EventType type,
		std::uint64_t nodeId,
		styles::StyleProperty prop,
		std::uint64_t seq
	)
	{
		if (events == nullptr)
		{
			return;
		}
		events->push_back(
			TransitionEventRecord{
				.Type = type,
				.Payload = TransitionComplete{
					.Node = nodeId,
					.Property = prop,
					.Sequence = seq,
				},
			}
		);
	}

	auto isLayoutAffectingProperty(styles::StyleProperty prop) -> bool
	{
		if (prop == styles::StyleProperty::LayoutDirection)
		{
			return true;
		}
		auto index = static_cast<std::size_t>(prop);
		if (index >= styles::StylePropertyCount)
		{
			return false;
		}
		constexpr std::uint8_t LayoutGroups =
			styles::GroupBit(styles::StylePropertyGroup::LayoutSizing) |
			styles::GroupBit(styles::StylePropertyGroup::LayoutSpacing) |
			styles::GroupBit(styles::StylePropertyGroup::LayoutFlex) |
			styles::GroupBit(styles::StylePropertyGroup::LayoutPosition);
		return (styles::GroupBitsOf[index] & LayoutGroups) != 0;
	}

	template <styles::StyleProperty P>
	void StepOne(
		styles::ComputedStyle& current,
		std::vector<ActiveTransition>& transitions,
		styles::ComputedStyle& target,
		double dt,
		bool& anyActive,
		std::uint8_t& liveChanged,
		std::uint64_t ownerId,
		std::vector<TransitionEventRecord>* events
	)
	{
		uint32_t transitionRef =
			target.Get<styles::StyleProperty::Transition>();
		if (transitionRef == 0)
		{
			if (auto* existing = findActiveTransition(transitions, P))
			{
				emitTransitionEvent(
					events,
					EventType::TransitionCancel,
					ownerId,
					P,
					existing->Seq
				);
			}
			removeActiveTransition(transitions, P);
			return;
		}

		using Value = styles::PropTraits<P>::Value;

		const styles::TransitionList& transitionList =
			styles::detail::resolveTransition(transitionRef);

		const styles::TransitionType* spec = transitionList.Find(
			styles::PropertySet::Set(P)
		);

		if (spec == nullptr)
		{
			if (auto* existing = findActiveTransition(transitions, P))
			{
				emitTransitionEvent(
					events,
					EventType::TransitionCancel,
					ownerId,
					P,
					existing->Seq
				);
			}
			removeActiveTransition(transitions, P);
			return;
		}

		bool reducedMotion = Application::main != nullptr &&
							 Application::main->ReducedMotion() &&
							 !spec->ForceMotion;

		Value goal = target.Get<P>();
		Value beforeValue = current.Get<P>();
		ActiveTransition* tr = findActiveTransition(transitions, P);

		auto isBackward = [](const ActiveTransition& t) -> bool
		{
			return t.RepeatType != anim::RepeatType::Loop &&
				   (t.Iteration & 1) != 0;
		};
		auto hasMoreIterations = [](const ActiveTransition& t) -> bool
		{ return t.Repeat < 0 || t.Iteration < t.Repeat; };

		if (tr == nullptr)
		{
			Value present = current.Get<P>();
			if (present == goal)
			{
				return;
			}

			ActiveTransition fresh;
			fresh.Prop = P;
			fresh.From = styles::detail::encodeStyleEntry(P, present);
			fresh.Goal = styles::detail::encodeStyleEntry(P, goal);
			fresh.Duration = spec->Duration;
			fresh.Curve = spec->Curve;
			fresh.Delay = spec->Delay;
			fresh.Repeat = spec->Repeat;
			fresh.RepeatType = spec->RepeatType;
			fresh.RepeatDelay = 0.0F;
			fresh.Iteration = 0;
			fresh.Spring.Reset(spec->InitialVelocity);
			fresh.Seq = nextTransitionSequence();
			emitTransitionEvent(
				events,
				EventType::TransitionBegin,
				ownerId,
				P,
				fresh.Seq
			);
			transitions.push_back(fresh);
			tr = &transitions.back();
		}
		else if (styles::getStyleEntryValue<Value>(tr->Goal) != goal)
		{
			Value present = current.Get<P>();
			float carried = 0.0F;
			if (tr->Curve.Kind == anim::CurveKind::Spring &&
				spec->Curve.Kind == anim::CurveKind::Spring)
			{
				auto oldFrom = styles::getStyleEntryValue<Value>(tr->From);
				auto oldGoal = styles::getStyleEntryValue<Value>(tr->Goal);
				float oldDelta = anim::delta(oldFrom, oldGoal);
				float newDelta = anim::delta(present, goal);
				if (oldDelta != 0.0F && newDelta != 0.0F)
				{
					carried = tr->Spring.Velocity * (oldDelta / newDelta);
				}
			}

			emitTransitionEvent(
				events,
				EventType::TransitionCancel,
				ownerId,
				P,
				tr->Seq
			);
			tr->From = styles::detail::encodeStyleEntry(P, present);
			tr->Goal = styles::detail::encodeStyleEntry(P, goal);
			tr->Elapsed = 0.0F;
			tr->Progress = 0.0F;
			tr->Spring.Reset(carried);
			tr->Duration = spec->Duration;
			tr->Curve = spec->Curve;
			tr->Delay = spec->Delay;
			tr->RepeatDelay = 0.0F;
			tr->Repeat = spec->Repeat;
			tr->RepeatType = spec->RepeatType;
			tr->Iteration = 0;
			tr->Seq = nextTransitionSequence();
			emitTransitionEvent(
				events,
				EventType::TransitionBegin,
				ownerId,
				P,
				tr->Seq
			);
		}

		if (reducedMotion)
		{
			tr->Duration = 0.0F;
			tr->Delay = 0.0F;
			tr->RepeatDelay = 0.0F;
			tr->Repeat = 0;
			tr->Curve = anim::Curve{.Kind = anim::CurveKind::Linear};
			tr->Spring.Reset(0.0F);
		}

		float remainingDt = std::max(0.0F, static_cast<float>(dt));
		float t = isBackward(*tr) ? 1.0F : 0.0F;
		bool settled = false;

		for (int guard = 0; guard < 64; ++guard)
		{
			if (tr->Delay > 1e-6F)
			{
				float wait = std::min(remainingDt, tr->Delay);
				tr->Delay -= wait;
				remainingDt -= wait;
				t = 0.0F;
				if (tr->Delay > 1e-6F)
				{
					break;
				}
				tr->Delay = 0.0F;
				tr->Iteration = 0;
				tr->Elapsed = 0.0F;
				tr->Progress = 0.0F;
				if (remainingDt <= 0.0F)
				{
					t = isBackward(*tr) ? 1.0F : 0.0F;
					break;
				}
				continue;
			}

			if (tr->RepeatDelay > 1e-6F)
			{
				float wait = std::min(remainingDt, tr->RepeatDelay);
				tr->RepeatDelay -= wait;
				remainingDt -= wait;
				t = isBackward(*tr) ? 0.0F : 1.0F;
				if (tr->RepeatDelay > 1e-6F)
				{
					break;
				}
				tr->RepeatDelay = 0.0F;
				tr->Iteration += 1;
				tr->Elapsed = 0.0F;
				tr->Progress = 0.0F;
				tr->Spring.Reset(0.0F);
				t = isBackward(*tr) ? 1.0F : 0.0F;
				if (remainingDt <= 0.0F)
				{
					break;
				}
				continue;
			}

			bool backward = isBackward(*tr);
			if (tr->Curve.Kind == anim::CurveKind::Spring)
			{
				if (remainingDt > 0.0F)
				{
					tr->Progress = anim::springStep(
						tr->Progress,
						1.0F,
						tr->Spring,
						tr->Curve,
						remainingDt
					);
					remainingDt = 0.0F;
				}
				t = backward ? 1.0F - tr->Progress : tr->Progress;
				if (!anim::springSettled(tr->Progress, 1.0F, tr->Spring))
				{
					break;
				}
				t = backward ? 0.0F : 1.0F;
				if (hasMoreIterations(*tr))
				{
					if (spec->RepeatDelay > 1e-6F)
					{
						tr->RepeatDelay = spec->RepeatDelay;
						if (remainingDt <= 0.0F)
						{
							break;
						}
						continue;
					}
					tr->Iteration += 1;
					tr->Elapsed = 0.0F;
					tr->Progress = 0.0F;
					tr->Spring.Reset(0.0F);
					t = isBackward(*tr) ? 1.0F : 0.0F;
					break;
				}
				settled = true;
				break;
			}

			float duration = tr->Duration;
			if (duration <= 0.0F)
			{
				t = backward ? 0.0F : 1.0F;
				if (hasMoreIterations(*tr))
				{
					if (spec->RepeatDelay > 1e-6F)
					{
						tr->RepeatDelay = spec->RepeatDelay;
						if (remainingDt <= 0.0F)
						{
							break;
						}
						continue;
					}
					tr->Iteration += 1;
					tr->Elapsed = 0.0F;
					tr->Progress = 0.0F;
					tr->Spring.Reset(0.0F);
					t = isBackward(*tr) ? 1.0F : 0.0F;
					remainingDt = 0.0F;
					break;
				}
				settled = true;
				remainingDt = 0.0F;
				break;
			}

			float left = duration - tr->Elapsed;
			float step = std::min(remainingDt, left);
			tr->Elapsed += step;
			remainingDt -= step;
			float u = std::clamp(tr->Elapsed / duration, 0.0F, 1.0F);
			float eased = anim::sample(tr->Curve, u);
			if (tr->RepeatType == anim::RepeatType::Reverse && backward)
			{
				t = anim::sample(tr->Curve, 1.0F - u);
			}
			else if (tr->RepeatType == anim::RepeatType::Mirror && backward)
			{
				t = 1.0F - eased;
			}
			else
			{
				t = eased;
			}

			if (tr->Elapsed < duration - 1e-6F)
			{
				break;
			}

			tr->Elapsed = duration;
			t = backward ? 0.0F : 1.0F;
			if (hasMoreIterations(*tr))
			{
				if (spec->RepeatDelay > 1e-6F)
				{
					tr->RepeatDelay = spec->RepeatDelay;
					if (remainingDt <= 0.0F)
					{
						break;
					}
					continue;
				}
				tr->Iteration += 1;
				tr->Elapsed = 0.0F;
				tr->Progress = 0.0F;
				tr->Spring.Reset(0.0F);
				if (remainingDt <= 0.0F)
				{
					t = isBackward(*tr) ? 1.0F : 0.0F;
					break;
				}
				continue;
			}
			settled = true;
			break;
		}

		if (settled)
		{
			auto fromValue = styles::getStyleEntryValue<Value>(tr->From);
			bool backward = isBackward(*tr);
			std::uint64_t seq = tr->Seq;
			Value finalValue = backward ? fromValue : goal;
			target.Set<P>(finalValue);
			if (!(beforeValue == finalValue))
			{
				liveChanged |= styles::GroupBitsOf[static_cast<std::size_t>(P)];
			}
			emitTransitionEvent(
				events,
				EventType::TransitionComplete,
				ownerId,
				P,
				seq
			);
			removeActiveTransition(transitions, P);
		}
		else
		{
			target.Blend(P, tr->From, tr->Goal, t);
			const Value& nowValue = target.Get<P>();
			if (!(beforeValue == nowValue))
			{
				liveChanged |= styles::GroupBitsOf[static_cast<std::size_t>(P)];
			}
			anyActive = true;
		}
	}

	void advanceAll(
		styles::ComputedStyle& current,
		std::vector<ActiveTransition>& transitions,
		styles::ComputedStyle& target,
		double dt,
		bool& anyActive,
		std::uint8_t& liveChanged,
		std::uint64_t ownerId,
		std::vector<TransitionEventRecord>* events
	)
	{
#define mc_animatable(name)                                                    \
	StepOne<styles::StyleProperty::name>(                                      \
		current,                                                               \
		transitions,                                                           \
		target,                                                                \
		dt,                                                                    \
		anyActive,                                                             \
		liveChanged,                                                           \
		ownerId,                                                               \
		events                                                                 \
	);
		mc_animatableProperties
#undef mc_animatable
	}

	auto Node::AdvanceTransitions(
		styles::ComputedStyle& current,
		styles::ComputedStyle& goal,
		double dt
	) -> std::uint8_t
	{
		if (Transitions.empty() &&
			goal.Get<styles::StyleProperty::Transition>() == 0)
		{
			current = goal;
			return 0;
		}

		bool anyActive = false;
		std::vector<TransitionEventRecord> events;

		bool hadLayoutTransition = false;
		for (const auto& tr : Transitions)
		{
			if (isLayoutAffectingProperty(tr.Prop))
			{
				hadLayoutTransition = true;
				break;
			}
		}

		std::uint8_t liveChanged = 0;
		advanceAll(
			current,
			Transitions,
			goal,
			dt,
			anyActive,
			liveChanged,
			Id,
			&events
		);

		current = goal;

		for (const auto& record : events)
		{
			DispatchTransitionEvent(record.Type, record.Payload);
		}

		if (anyActive)
		{
			if (auto* ctx = useContext(); ctx->_currentSurface != nullptr)
			{
				ctx->_currentSurface->MarkAnimating();
			}
		}

		bool hasLayoutTransition = false;
		for (const auto& tr : Transitions)
		{
			if (isLayoutAffectingProperty(tr.Prop))
			{
				hasLayoutTransition = true;
				break;
			}
		}

		if (hadLayoutTransition || hasLayoutTransition)
		{
			SelfLayoutTransitioning = true;
			if (auto* ctx = useContext();
				ctx != nullptr && ctx->_currentSurface != nullptr)
			{
				ctx->_currentSurface->MarkLayoutAnimating();
			}
		}

		return liveChanged;
	}

	void Node::DispatchTransitionEvent(
		EventType type,
		const TransitionComplete& event
	)
	{
		if (Events != nullptr)
		{
			TransitionComplete payload = event;
			switch (type)
			{
			case EventType::TransitionBegin:
				Events->Call(events::TransitionBegin, payload);
				break;
			case EventType::TransitionCancel:
				Events->Call(events::TransitionCancel, payload);
				break;
			case EventType::TransitionComplete:
				Events->Call(events::TransitionComplete, payload);
				break;
			default:
				break;
			}
		}

		std::vector<std::function<void(const TransitionComplete&)>> callbacks;
		for (const auto& listener : TransitionListeners)
		{
			if (listener.Type != type || !listener.Callback)
			{
				continue;
			}
			if (listener.Property != styles::StyleProperty::None &&
				listener.Property != event.Property)
			{
				continue;
			}
			callbacks.push_back(listener.Callback);
		}
		for (const auto& callback : callbacks)
		{
			callback(event);
		}
	}

	constexpr float FlipRestDelta = 0.05F;
	constexpr float FlipRestSpeed = 1.0F;

	auto configureFlipSpring(anim::SpringState& spring, float velocity) -> void
	{
		spring.Reset(velocity);
		spring.RestDelta = FlipRestDelta;
		spring.RestSpeed = FlipRestSpeed;
	}

	auto Node::AdvanceFlips(double dt, bool suppressStart, bool& anyActive)
		-> bool
	{
		bool reducedMotion = Application::main != nullptr &&
							 Application::main->ReducedMotion();
		bool changed = false;
		std::vector<Node*> stack;
		stack.push_back(this);

		while (!stack.empty())
		{
			Node* node = stack.back();
			stack.pop_back();
			if (node == nullptr || node->Life != NodeLife::Alive)
			{
				continue;
			}
			for (auto& child : node->Children)
			{
				if (child != nullptr)
				{
					stack.push_back(child.get());
				}
			}
			if (node == this || node->IsTransparent() ||
				node->YogaNode == nullptr)
			{
				continue;
			}

			FlipState& flip = node->Flip;
			bool nodeChanged = false;

			if (!flip.HasPrev)
			{
				flip.HasPrev = true;
				flip.PrevRelPos = node->RelPos;
			}
			else
			{
				Vector2 delta{
					.X = flip.PrevRelPos.X - node->RelPos.X,
					.Y = flip.PrevRelPos.Y - node->RelPos.Y,
				};
				flip.PrevRelPos = node->RelPos;

				if (reducedMotion)
				{
					if (flip.Active || flip.Offset.X != 0.0F ||
						flip.Offset.Y != 0.0F)
					{
						flip.Offset = {};
						flip.From = {};
						flip.Active = false;
						flip.Duration = 0.0F;
						flip.Elapsed = 0.0F;
						nodeChanged = true;
					}
				}
				else if (
					(delta.X != 0.0F || delta.Y != 0.0F) &&
					node->FlipCfg.Armed && !node->SelfLayoutTransitioning &&
					!suppressStart
				)
				{
					Vector2 oldOffset = flip.Offset;
					flip.Offset.X += delta.X;
					flip.Offset.Y += delta.Y;
					flip.From = flip.Offset;
					flip.Elapsed = 0.0F;
					flip.Curve = node->FlipCfg.Curve;
					flip.Duration = node->FlipCfg.Duration;
					if (!flip.Active)
					{
						flip.Active = true;
						configureFlipSpring(flip.SpringX, 0.0F);
						configureFlipSpring(flip.SpringY, 0.0F);
					}
					else
					{
						float vx = flip.SpringX.Velocity;
						float vy = flip.SpringY.Velocity;
						configureFlipSpring(flip.SpringX, vx);
						configureFlipSpring(flip.SpringY, vy);
					}
					if (flip.Offset.X != oldOffset.X ||
						flip.Offset.Y != oldOffset.Y)
					{
						nodeChanged = true;
					}
				}
			}

			if (flip.Active)
			{
				Vector2 before = flip.Offset;
				bool settled = false;
				if (flip.Curve.Kind == anim::CurveKind::Spring)
				{
					if (dt > 0.0)
					{
						flip.Offset.X = anim::springStep(
							flip.Offset.X,
							0.0F,
							flip.SpringX,
							flip.Curve,
							static_cast<float>(dt)
						);
						flip.Offset.Y = anim::springStep(
							flip.Offset.Y,
							0.0F,
							flip.SpringY,
							flip.Curve,
							static_cast<float>(dt)
						);
					}
					settled =
						anim::springSettled(
							flip.Offset.X,
							0.0F,
							flip.SpringX
						) &&
						anim::springSettled(flip.Offset.Y, 0.0F, flip.SpringY);
				}
				else
				{
					flip.Elapsed += static_cast<float>(std::max(0.0, dt));
					float t = flip.Duration > 0.0F
								  ? std::min(flip.Elapsed / flip.Duration, 1.0F)
								  : 1.0F;
					float eased = anim::sample(flip.Curve, t);
					flip.Offset.X = flip.From.X * (1.0F - eased);
					flip.Offset.Y = flip.From.Y * (1.0F - eased);
					settled = flip.Elapsed >= flip.Duration ||
							  flip.Duration <= 0.0F;
				}
				if (settled)
				{
					flip.Offset = {};
					flip.Active = false;
				}
				if (flip.Offset.X != before.X || flip.Offset.Y != before.Y)
				{
					nodeChanged = true;
				}
			}

			if (nodeChanged)
			{
				changed = true;
				node->MarkGeometryUp();
			}
			if (flip.Active)
			{
				anyActive = true;
			}
		}

		return changed;
	}

	auto Node::ResolvePartStyle(const Part& part) const -> styles::StyleList
	{
		styles::StyleList out = part.Style;

		if (Surface == nullptr)
		{
			return out;
		}

		const Application* app = Application::main;
		if (app != nullptr && !app->StyleSheets().Empty())
		{
			app->StyleSheets().ResolvePartInto(out, *this, part);
		}

		if (!Surface->StyleSheets().Empty())
		{
			Surface->StyleSheets().ResolvePartInto(out, *this, part);
		}

		return out;
	}

	void Node::AdvancePartTransitions(double dt, bool& anyActive)
	{
		mc_profileFunction();

		if (Parts == nullptr && PartTransitions.empty())
		{
			return;
		}

		std::vector<std::uint64_t> visited;
		visited.reserve(PartTransitions.size() + 8);

		auto& store = styles::detail::styleStore();

		auto advanceParts = [&](auto&& self,
								std::span<const Part> parts,
								const styles::ComputedStyle& parentStyle,
								std::uint64_t parentKey) -> void
		{
			for (std::size_t i = 0; i < parts.size(); ++i)
			{
				const Part& part = parts[i];
				std::uint64_t key = partKey(parentKey, part, i);
				visited.push_back(key);

				styles::StyleList declarations = ResolvePartStyle(part);

				styles::ComputedStyle target = styles::ComputedStyle::Cascade(
					declarations.Entries(),
					parentStyle
				);

				PartTransitionState& state = PartTransitions[key];

				if (!state.Initialized)
				{
					state.Current = store.Intern(target);
					state.Transitions.clear();
					state.Initialized = true;
				}
				else
				{
					const styles::ComputedStyle& current = store.Resolve(
						state.Current
					);
					std::uint8_t changed =
						styles::ComputedStyle::ChangedGroups(current, target);
					bool hasSpec =
						target.Get<styles::StyleProperty::Transition>() != 0;

					if (changed == 0 && state.Transitions.empty())
					{
						if (store.IsUnique(state.Current))
						{
							state.Current = store.Settle(state.Current);
						}
					}
					else if (state.Transitions.empty() && !hasSpec)
					{
						store.Release(state.Current);
						state.Current = store.Intern(target);
					}
					else
					{
						if (!store.IsUnique(state.Current))
						{
							state.Current = store.MakeUnique(
								store.Resolve(state.Current)
							);
						}

						styles::ComputedStyle& live = store.Mut(state.Current);
						std::uint8_t liveChanged = 0;
						advanceAll(
							live,
							state.Transitions,
							target,
							dt,
							anyActive,
							liveChanged,
							Id,
							nullptr
						);
						live = target;

						if (state.Transitions.empty())
						{
							state.Current = store.Settle(state.Current);
						}
					}
				}

				self(self, part.Parts, target, key);
			}
		};

		if (Parts != nullptr)
		{
			advanceParts(
				advanceParts,
				*Parts,
				ResolveStyle(),
				static_cast<std::uint64_t>(Id)
			);
		}

		for (auto it = PartTransitions.begin(); it != PartTransitions.end();)
		{
			if (std::ranges::find(visited, it->first) == visited.end())
			{
				store.Release(it->second.Current);
				it = PartTransitions.erase(it);
			}
			else
			{
				++it;
			}
		}
	}

	auto Node::FindTransition(styles::StyleProperty prop) -> ActiveTransition*
	{
		for (auto& transition : Transitions)
		{
			if (transition.Prop == prop)
			{
				return &transition;
			}
		}
		return nullptr;
	}

	void Node::RemoveTransition(styles::StyleProperty prop)
	{
		std::erase_if(
			Transitions,
			[prop](const ActiveTransition& t) -> auto { return t.Prop == prop; }
		);
	}

	auto samePathSource(const PathElement& a, const PathElement& b) -> bool
	{
		if (a.Source.index() != b.Source.index())
		{
			return false;
		}

		if (const auto* data = std::get_if<std::string>(&a.Source))
		{
			return *data == std::get<std::string>(b.Source);
		}

		return std::get<gfx::Path>(a.Source) == std::get<gfx::Path>(b.Source);
	}

	auto resolvePathGeometry(const PathElement& element)
		-> std::shared_ptr<const gfx::Path>
	{
		if (const auto* geometry = std::get_if<gfx::Path>(&element.Source))
		{
			return std::make_shared<gfx::Path>(*geometry);
		}

		auto geometry = std::make_shared<gfx::Path>();
		auto error = gfx::Path::ParsePathData(
			std::get<std::string>(element.Source),
			*geometry
		);

		if (!error.Ok)
		{
			mc_error(
				ErrorCode::UserSide,
				"invalid path data at offset {}: {}",
				error.Offset,
				error.Message
			);
		}

		return geometry;
	}

	auto pathNaturalSize(const Node& node) -> Vector2
	{
		const auto& element = std::get<PathElement>(node.Kind);

		if (element.ViewBox.has_value())
		{
			return {
				.X = element.ViewBox->Width,
				.Y = element.ViewBox->Height,
			};
		}

		if (node.Shape != nullptr && !node.Shape->IsEmpty())
		{
			Rectangle bounds = node.Shape->Bounds();
			return {
				.X = std::max(0.0F, bounds.X + bounds.Width),
				.Y = std::max(0.0F, bounds.Y + bounds.Height),
			};
		}

		return {};
	}

	auto measurePath(
		const YGNode* ref,
		float width,
		YGMeasureMode widthMode,
		float height,
		YGMeasureMode heightMode
	) -> YGSize
	{
		auto* self = static_cast<Node*>(YGNodeGetContext(ref));
		if (self == nullptr || !self->IsPath())
		{
			return {.width = 0.0F, .height = 0.0F};
		}

		Vector2 natural = pathNaturalSize(*self);
		const auto& element = std::get<PathElement>(self->Kind);

		bool widthFixed = widthMode == YGMeasureModeExactly;
		bool heightFixed = heightMode == YGMeasureModeExactly;
		bool hasAspect = element.ViewBox.has_value() && natural.X > 0.0F &&
						 natural.Y > 0.0F;

		float resolvedWidth = widthFixed ? width : natural.X;
		float resolvedHeight = heightFixed ? height : natural.Y;

		if (hasAspect && widthFixed && !heightFixed)
		{
			resolvedHeight = resolvedWidth * (natural.Y / natural.X);
		}
		else if (hasAspect && heightFixed && !widthFixed)
		{
			resolvedWidth = resolvedHeight / (natural.Y / natural.X);
		}

		if (widthMode == YGMeasureModeAtMost)
		{
			resolvedWidth = std::min(resolvedWidth, width);
		}
		if (heightMode == YGMeasureModeAtMost)
		{
			resolvedHeight = std::min(resolvedHeight, height);
		}

		return {
			.width = resolvedWidth,
			.height = resolvedHeight,
		};
	}

	auto Node::BuildNodeTree(const Element& element) -> std::unique_ptr<Node>
	{
		mc_profileFunction();

		auto node = std::make_unique<Node>();
		node->Id = nextNodeId.fetch_add(1, std::memory_order_relaxed);
		node->Key = element.Key;
		node->ElementId = element.Id;
		node->Classes = element.Class;
		node->InView = element.InView;
		node->InlineStyle = element.Style;
		node->Declared.Assign(element.Style);
		node->DepGroups = node->Declared.DependentGroups();
		node->Surface = useContext()->_currentSurface;

		if (node->Surface != nullptr)
		{
			node->Surface->MarkStyleSheetsStale(node->Id);
			if (node->InView)
			{
				node->Surface->TrackInView(node.get());
			}
		}

		useContext()->_nodes[node->Id] = node.get();

		std::visit(
			[&](const auto& arm) -> auto
			{
				using T = std::decay_t<decltype(arm)>;
				if constexpr (std::is_same_v<T, BoxElement>)
				{
					node->Kind = std::monostate{};
					std::size_t childIndex = 0;
					for (const auto& child : arm.Children)
					{
						auto childNode = BuildNodeTree(child);
						childNode->Parent = node.get();
						childNode->SiblingOrder = childIndex++;
						node->Children.push_back(std::move(childNode));
					}
				}
				else if constexpr (std::is_same_v<T, TextElement>)
				{
					node->Kind = arm;
				}
				else if constexpr (std::is_same_v<T, ComponentElement>)
				{
					node->Kind = ComponentElement{
						.Fn = arm.Fn,
						.Props = arm.Props,
						.Name = arm.Name,
						.Type = arm.Type,
					};
				}
				else if constexpr (std::is_same_v<T, FragmentElement>)
				{
					node->Kind = FragmentElement{};
					std::size_t childIndex = 0;
					for (const auto& child : arm.Children)
					{
						auto childNode = BuildNodeTree(child);
						childNode->Parent = node.get();
						childNode->SiblingOrder = childIndex++;
						node->Children.push_back(std::move(childNode));
					}
				}
				else if constexpr (std::is_same_v<T, PathElement>)
				{
					node->Kind = arm;
					node->Shape = resolvePathGeometry(arm);
				}
			},
			element.Node
		);

		node->Events = element.Events;
		node->Focus = element.Focus;
		node->A11y = element.A11y;
		node->Parts = element.Parts;

		if (!node->IsTransparent())
		{
			node->YogaNode = YGNodeNew();
			YGNodeSetContext(node->YogaNode, node.get());
			if (node->IsText())
			{
				YGNodeSetMeasureFunc(
					node->YogaNode,
					&mocca::mtext::detail::measureFunc
				);
			}
			else if (node->IsPath())
			{
				YGNodeSetMeasureFunc(node->YogaNode, &measurePath);
			}
		}

		return node;
	}

	auto Node::GetX() const -> float
	{
		return LayoutPos.X;
	}

	auto Node::GetY() const -> float
	{
		return LayoutPos.Y;
	}

	struct NodeSpace
	{
		bool Clips = false;
		bool Scrolls = false;
		bool HasTransform = false;
		bool Invertible = true;
		gfx::Matrix NodeTransform = gfx::Matrix::Identity();
		gfx::Matrix ParentToLocal = gfx::Matrix::Identity();
	};

	auto computeNodeSpace(const Node& node, const Rectangle& box) -> NodeSpace
	{
		NodeSpace space{};

		if (node.IsBox())
		{
			auto overflow =
				node.ResolveStyle().Get<styles::StyleProperty::Overflow>();
			space.Clips = overflow == styles::OverflowType::Hidden ||
						  overflow == styles::OverflowType::Scroll;
			space.Scrolls = overflow == styles::OverflowType::Scroll;
		}

		space.NodeTransform = ComputeNodeTransform(node, box);

		if (auto inverse = space.NodeTransform.Invert(); inverse)
		{
			space.ParentToLocal = *inverse;
			space.HasTransform = !space.NodeTransform.IsIdentity();
		}
		else
		{
			space.Invertible = false;
		}

		return space;
	}

	auto narrowCull(
		const Rectangle& parentCull,
		const NodeSpace& space,
		const Rectangle& box,
		const Vector2& scroll
	) -> Rectangle
	{
		if (!space.Invertible)
		{
			return {};
		}

		Rectangle cull = space.ParentToLocal.MapRect(parentCull);
		if (space.Clips)
		{
			cull = cull.Intersect(box);
		}
		if (space.Scrolls)
		{
			cull.X += scroll.X;
			cull.Y += scroll.Y;
		}
		return cull;
	}

	auto mapPointToChild(
		const NodeSpace& space,
		const Rectangle& box,
		const Vector2& scroll,
		Vector2 parentPoint
	) -> std::optional<Vector2>
	{
		if (!space.Invertible)
		{
			return std::nullopt;
		}

		Vector2 local = space.ParentToLocal.MapPoint(parentPoint);
		if (space.Clips && !box.Contains(local))
		{
			return std::nullopt;
		}
		if (space.Scrolls)
		{
			local.X += scroll.X;
			local.Y += scroll.Y;
		}
		return local;
	}

	auto inflateRect(const Rectangle& rect, float by) -> Rectangle
	{
		return {
			.X = rect.X - by,
			.Y = rect.Y - by,
			.Width = rect.Width + (by * 2.0F),
			.Height = rect.Height + (by * 2.0F),
		};
	}

	auto expandRadii(const CornerRadii& radii, float by) -> CornerRadii
	{
		return {
			.TopLeft = std::max(0.0F, radii.TopLeft + by),
			.TopRight = std::max(0.0F, radii.TopRight + by),
			.BottomRight = std::max(0.0F, radii.BottomRight + by),
			.BottomLeft = std::max(0.0F, radii.BottomLeft + by),
		};
	}

	void paintBorder(
		gfx::Canvas& canvas,
		const styles::BoxVisual& deco,
		const RRect& outer,
		float opacity
	)
	{
		auto paint = gfx::Paint::Fill(deco.BorderColor);
		paint.Opacity = opacity;
		RRect inner = outer.Inset(deco.Border);

		if (inner.IsEmpty())
		{
			canvas.DrawRRect(outer, paint);
		}
		else
		{
			canvas.DrawDRRect(outer, inner, paint);
		}
	}

	void paintOutline(
		gfx::Canvas& canvas,
		const styles::BoxVisual& deco,
		const Rectangle& rect,
		float opacity
	)
	{
		const auto& outline = deco.Outline;
		if (outline.Width <= 0 || outline.Tint.A == 0)
		{
			return;
		}

		RRect outer{
			.Rect = inflateRect(rect, outline.Offset + outline.Width),
			.Radii = expandRadii(deco.Radius, outline.Offset + outline.Width),
		};
		RRect inner{
			.Rect = inflateRect(rect, outline.Offset),
			.Radii = expandRadii(deco.Radius, outline.Offset),
		};

		auto paint = gfx::Paint::Fill(outline.Tint);
		paint.Opacity = opacity;

		if (inner.IsEmpty())
		{
			canvas.DrawRRect(outer, paint);
		}
		else
		{
			canvas.DrawDRRect(outer, inner, paint);
		}
	}

	void paintDecoration(
		gfx::Canvas& canvas,
		const styles::BoxVisual& deco,
		const Rectangle& rect,
		bool squareAsRect = false,
		float parentOpacity = 1.0F
	)
	{
		float opacity = parentOpacity * deco.Opacity;

		RRect outer{
			.Rect = rect,
			.Radii = deco.Radius,
		};

		if (deco.HasFill)
		{
			auto fill = deco.Fill;
			fill.Opacity = opacity;
			if (squareAsRect && !deco.Radius.HasRadius())
			{
				canvas.DrawRect(rect, fill);
			}
			else
			{
				canvas.DrawRRect(outer, fill);
			}
		}
		if (deco.HasImage)
		{
			gfx::Paint paint{};
			paint.Opacity = opacity;
			for (const auto& image : deco.Images)
			{
				canvas.DrawImage(image, outer, paint);
			}
		}
		if (deco.HasBorder)
		{
			paintBorder(canvas, deco, outer, opacity);
		}
		if (deco.HasOutline)
		{
			paintOutline(canvas, deco, rect, opacity);
		}
	}

	auto Node::ResolveDecoration(float w, float h) -> const styles::BoxVisual*
	{
		bool sizeChanged = w != DecoWidth || h != DecoHeight;
		if (DecoDirty ||
			(Deco != nullptr && Deco->SizeDependent && sizeChanged))
		{
			_resolveDecoration(w, h);
		}

		return Deco.get();
	}

	void Node::_resolveDecoration(float w, float h)
	{
		styles::BoxVisual deco = styles::resolveBoxVisual(ResolveStyle(), w, h);

		Deco = deco.IsEmpty() ? nullptr
							  : std::make_unique<styles::BoxVisual>(deco);
		DecoWidth = w;
		DecoHeight = h;
		DecoDirty = false;
	}

	struct PartRefs
	{
		Rectangle HostBox{};
		Rectangle ContentBox{};
		const mtext::TextLayout* Layout = nullptr;
		Rectangle TextOrigin{};
		styles::TextAlignment Align = styles::TextAlignment::Start;
	};

	auto contentExtentRect(const Node& node, const Rectangle& box) -> Rectangle
	{
		if (!node.IsBox() ||
			node.ResolveStyle().Get<styles::StyleProperty::Overflow>() !=
				styles::OverflowType::Scroll)
		{
			return box;
		}

		float maxX = 0.0F;
		float maxY = 0.0F;
		contentExtent(&node, maxX, maxY);

		return {
			.X = box.X,
			.Y = box.Y,
			.Width = std::max(box.Width, maxX - node.GetX()),
			.Height = std::max(box.Height, maxY - node.GetY()),
		};
	}

	using PartTransitionMap =
		std::unordered_map<std::uint64_t, PartTransitionState>;

	auto cachedPartStyle(const PartTransitionMap* states, std::uint64_t key)
		-> const styles::ComputedStyle*
	{
		if (states == nullptr)
		{
			return nullptr;
		}

		auto it = states->find(key);
		if (it == states->end() || !it->second.Initialized)
		{
			return nullptr;
		}

		return &styles::detail::styleStore().Resolve(it->second.Current);
	}

	struct PartBox
	{
		Rectangle Border{};
		Rectangle Content{};
	};

	auto partAnimating(const PartTransitionMap* states, std::uint64_t key)
		-> bool
	{
		if (states == nullptr)
		{
			return false;
		}

		auto it = states->find(key);
		return it != states->end() && !it->second.Transitions.empty();
	}

	auto partEdgeSize(
		const styles::Length& padding,
		const styles::Length& border,
		float basis,
		float emBasis
	) -> float
	{
		return detail::resolveLength(padding, basis, emBasis) +
			   detail::resolveLength(border, basis, emBasis);
	}

	auto resolvePartBox(
		const styles::ComputedStyle& style,
		const Rectangle& reference,
		float emBasis,
		bool allowOvershoot
	) -> PartBox
	{
		auto x = PartAxis::Resolve(
			detail::specifiedLength(style.LayoutPosition.Left),
			detail::specifiedLength(style.LayoutPosition.Right),
			detail::specifiedLength(style.LayoutSizing.Width),
			reference.X,
			reference.Width,
			reference.Width,
			emBasis,
			style.LayoutSpacing.MarginLeft,
			style.LayoutSpacing.MarginRight,
			allowOvershoot
		);

		auto y = PartAxis::Resolve(
			detail::specifiedLength(style.LayoutPosition.Top),
			detail::specifiedLength(style.LayoutPosition.Bottom),
			detail::specifiedLength(style.LayoutSizing.Height),
			reference.Y,
			reference.Height,
			reference.Height,
			emBasis,
			style.LayoutSpacing.MarginTop,
			style.LayoutSpacing.MarginBottom,
			allowOvershoot
		);

		Rectangle border{
			.X = x.Pos,
			.Y = y.Pos,
			.Width = x.Size,
			.Height = y.Size,
		};

		float left = partEdgeSize(
			style.LayoutSpacing.PaddingLeft,
			style.LayoutSpacing.BorderLeft,
			reference.Width,
			emBasis
		);
		float right = partEdgeSize(
			style.LayoutSpacing.PaddingRight,
			style.LayoutSpacing.BorderRight,
			reference.Width,
			emBasis
		);
		float top = partEdgeSize(
			style.LayoutSpacing.PaddingTop,
			style.LayoutSpacing.BorderTop,
			reference.Height,
			emBasis
		);
		float bottom = partEdgeSize(
			style.LayoutSpacing.PaddingBottom,
			style.LayoutSpacing.BorderBottom,
			reference.Height,
			emBasis
		);

		return {
			.Border = border,
			.Content = {
				.X = border.X + left,
				.Y = border.Y + top,
				.Width = std::max(0.0F, border.Width - left - right),
				.Height = std::max(0.0F, border.Height - top - bottom),
			},
		};
	}

	void paintPart(
		gfx::Canvas& canvas,
		const Node& host,
		const Part& part,
		std::size_t siblingIndex,
		std::uint64_t parentKey,
		const PartTransitionMap* states,
		const styles::ComputedStyle& parentStyle,
		const Rectangle& reference,
		const Rectangle& hostBox,
		float opacity
	)
	{
		styles::ComputedStyle resolved;
		std::uint64_t key = partKey(parentKey, part, siblingIndex);
		const styles::ComputedStyle* style = cachedPartStyle(states, key);

		if (style == nullptr)
		{
			styles::StyleList declarations = host.ResolvePartStyle(part);
			resolved = styles::ComputedStyle::Cascade(
				declarations.Entries(),
				parentStyle
			);
			style = &resolved;
		}

		if (style->Get<styles::StyleProperty::Visibility>() ==
			styles::VisibilityType::Hidden)
		{
			return;
		}

		float effective = opacity *
						  std::clamp(
							  style->Get<styles::StyleProperty::Opacity>(),
							  0.0F,
							  1.0F
						  );
		if (effective <= 0.0F)
		{
			return;
		}

		float emBasis = style->Inherited.FontSize.Value;

		PartBox layout = resolvePartBox(
			*style,
			reference,
			emBasis,
			partAnimating(states, key)
		);
		Rectangle rect = layout.Border;

		if (part.Anchor.Tag == PartAnchor::Kind::Caret)
		{
			rect.Width = std::max(rect.Width, 1.0F);
			rect.Height = std::max(rect.Height, 1.0F);
			rect.X = std::clamp(
				rect.X,
				hostBox.X,
				hostBox.X + hostBox.Width - rect.Width
			);
			rect.Y = std::clamp(
				rect.Y,
				hostBox.Y,
				hostBox.Y + hostBox.Height - rect.Height
			);
		}

		for (std::size_t i = 0; i < part.Parts.size(); ++i)
		{
			const Part& nested = part.Parts[i];
			if (nested.Layer == PartLayer::Behind)
			{
				paintPart(
					canvas,
					host,
					nested,
					i,
					key,
					states,
					*style,
					layout.Content,
					hostBox,
					effective
				);
			}
		}

		if (!rect.IsEmpty())
		{
			styles::BoxVisual visual =
				styles::resolveBoxVisual(*style, rect.Width, rect.Height);

			if (!visual.IsEmpty())
			{
				paintDecoration(canvas, visual, rect, true, opacity);
			}
		}

		for (std::size_t i = 0; i < part.Parts.size(); ++i)
		{
			const Part& nested = part.Parts[i];
			if (nested.Layer == PartLayer::Above)
			{
				paintPart(
					canvas,
					host,
					nested,
					i,
					key,
					states,
					*style,
					layout.Content,
					hostBox,
					effective
				);
			}
		}
	}

	void paintParts(
		gfx::Canvas& canvas,
		const Node& host,
		std::span<const Part> parts,
		PartLayer layer,
		PartSpace space,
		const styles::ComputedStyle& parentStyle,
		const PartRefs& refs,
		const PartTransitionMap* states,
		std::uint64_t hostKey,
		float opacity
	)
	{
		for (std::size_t i = 0; i < parts.size(); ++i)
		{
			const Part& part = parts[i];

			if (part.Layer != layer)
			{
				continue;
			}

			auto effectiveSpace = part.Anchor.Tag == PartAnchor::Kind::Box
									  ? part.Space
									  : PartSpace::Content;
			if (effectiveSpace != space)
			{
				continue;
			}

			switch (part.Anchor.Tag)
			{
			case PartAnchor::Kind::Box:
				paintPart(
					canvas,
					host,
					part,
					i,
					hostKey,
					states,
					parentStyle,
					space == PartSpace::Content ? refs.ContentBox
												: refs.HostBox,
					refs.HostBox,
					opacity
				);
				break;
			case PartAnchor::Kind::Range:
			{
				mc_assert(
					refs.Layout != nullptr,
					"a Range part needs a text host"
				);
				if (refs.Layout == nullptr)
				{
					break;
				}

				for (const auto& span : mtext::TextGeometry::SpanBoxes(
						 *refs.Layout,
						 part.Anchor.Range.Start,
						 part.Anchor.Range.End,
						 refs.TextOrigin.Width,
						 refs.Align
					 ))
				{
					paintPart(
						canvas,
						host,
						part,
						i,
						hostKey,
						states,
						parentStyle,
						{
							.X = refs.TextOrigin.X + span.X,
							.Y = refs.TextOrigin.Y + span.Top,
							.Width = span.Width,
							.Height = span.Height,
						},
						refs.HostBox,
						opacity
					);
				}
				break;
			}
			case PartAnchor::Kind::Caret:
			{
				mc_assert(
					refs.Layout != nullptr,
					"a Caret part needs a text host"
				);
				if (refs.Layout == nullptr)
				{
					break;
				}

				auto caret = mtext::TextGeometry::CaretAt(
					*refs.Layout,
					{
						.Offset = part.Anchor.Range.Start,
						.Affinity = part.Anchor.Affinity,
					},
					refs.TextOrigin.Width,
					refs.Align
				);

				paintPart(
					canvas,
					host,
					part,
					i,
					hostKey,
					states,
					parentStyle,
					{
						.X = std::round(refs.TextOrigin.X + caret.X),
						.Y = std::round(refs.TextOrigin.Y + caret.Y),
						.Width = 0.0F,
						.Height = std::round(caret.Height),
					},
					refs.HostBox,
					opacity
				);
				break;
			}
			}
		}
	}

	auto isTransformAnimating(const Node& node) -> bool
	{
		for (const Node* n = &node; n != nullptr; n = n->Parent)
		{
			for (const auto& transition : n->Transitions)
			{
				switch (transition.Prop)
				{
				case styles::StyleProperty::Scale:
				case styles::StyleProperty::Translate:
				case styles::StyleProperty::Rotate:
					return true;
				default:
					break;
				}
			}
		}

		return false;
	}

	void paintTextContent(
		Node& node,
		gfx::Canvas& canvas,
		const Rectangle& contentBox,
		const std::shared_ptr<const mtext::TextLayout>& layout,
		float opacity
	)
	{
		mc_profileFunction();

		const auto& textElement = std::get<TextElement>(node.Kind);
		const auto& nodeStyle = node.ResolveStyle();

		auto paint = gfx::Paint::Fill(
			nodeStyle.Get<styles::StyleProperty::TextColor>()
		);
		paint.Opacity = opacity;

		canvas.DrawText(
			gfx::cmds::DrawTextCmd{
				.Position = {.X = contentBox.X, .Y = contentBox.Y},
				.Content = textElement.Content,
				.Paint = paint,
				.Size = nodeStyle.Get<styles::StyleProperty::FontSize>().Value,
				.Face = layout->Face,
				.Layout = layout,
				.BoxWidth = contentBox.Width,
				.Align = nodeStyle.Get<styles::StyleProperty::TextAlign>(),
				.Animating = isTransformAnimating(node),
			}
		);
	}

	auto toGfxStrokeCap(styles::StrokeCapType cap) -> gfx::StrokeCap
	{
		switch (cap)
		{
		case styles::StrokeCapType::Round:
			return gfx::StrokeCap::Round;
		case styles::StrokeCapType::Square:
			return gfx::StrokeCap::Square;
		case styles::StrokeCapType::Butt:
			break;
		}

		return gfx::StrokeCap::Butt;
	}

	auto toGfxStrokeJoin(styles::StrokeJoinType join) -> gfx::StrokeJoin
	{
		switch (join)
		{
		case styles::StrokeJoinType::Round:
			return gfx::StrokeJoin::Round;
		case styles::StrokeJoinType::Bevel:
			return gfx::StrokeJoin::Bevel;
		case styles::StrokeJoinType::Miter:
			break;
		}

		return gfx::StrokeJoin::Miter;
	}

	auto toGfxFillRule(styles::FillRuleType rule) -> gfx::FillType
	{
		return rule == styles::FillRuleType::EvenOdd ? gfx::FillType::EvenOdd
													 : gfx::FillType::Winding;
	}

	auto pathStrokeBasis(
		const Rectangle& contentBox,
		const std::optional<Rectangle>& viewBox
	) -> float
	{
		Rectangle viewport = viewBox.value_or(contentBox);
		float diagonal = std::sqrt(
			(viewport.Width * viewport.Width) +
			(viewport.Height * viewport.Height)
		);

		return diagonal / std::numbers::sqrt2_v<float>;
	}

	auto pathFitMatrix(
		const Rectangle& box,
		const Rectangle& viewBox,
		gfx::PathFit fit
	) -> gfx::Matrix
	{
		if (box.IsEmpty() || viewBox.Width <= 0.0F || viewBox.Height <= 0.0F)
		{
			return gfx::Matrix::Identity();
		}

		float scaleX = box.Width / viewBox.Width;
		float scaleY = box.Height / viewBox.Height;

		if (fit == gfx::PathFit::Contain)
		{
			scaleX = scaleY = std::min(scaleX, scaleY);
		}
		else if (fit == gfx::PathFit::Cover)
		{
			scaleX = scaleY = std::max(scaleX, scaleY);
		}

		float tx = box.X + ((box.Width - (viewBox.Width * scaleX)) * 0.5F) -
				   (viewBox.X * scaleX);
		float ty = box.Y + ((box.Height - (viewBox.Height * scaleY)) * 0.5F) -
				   (viewBox.Y * scaleY);

		return gfx::Matrix::Concat(
			gfx::Matrix::Translate(tx, ty),
			gfx::Matrix::Scale(scaleX, scaleY)
		);
	}

	void paintPathContent(
		Node& node,
		gfx::Canvas& canvas,
		const Rectangle& contentBox,
		float opacity
	)
	{
		if (contentBox.IsEmpty() || node.Shape == nullptr ||
			node.Shape->IsEmpty())
		{
			return;
		}

		const auto& element = std::get<PathElement>(node.Kind);
		const auto& nodeStyle = node.ResolveStyle();

		Color textColor = nodeStyle.Get<styles::StyleProperty::TextColor>();
		Color fillColor = styles::resolveColor(
			nodeStyle.Get<styles::StyleProperty::FillColor>(),
			textColor
		);
		Color strokeColor = styles::resolveColor(
			nodeStyle.Get<styles::StyleProperty::StrokeColor>(),
			textColor
		);
		float strokeWidth = std::max(
			0.0F,
			styles::detail::resolveLengthPx(
				nodeStyle.Get<styles::StyleProperty::StrokeWidth>(),
				pathStrokeBasis(contentBox, element.ViewBox)
			)
		);

		bool hasFill = fillColor.A > 0;
		bool hasStroke = strokeColor.A > 0 && strokeWidth > 0.0F;
		if (!hasFill && !hasStroke)
		{
			return;
		}

		gfx::Matrix fit = gfx::Matrix::Identity();
		if (element.ViewBox.has_value())
		{
			fit = pathFitMatrix(contentBox, *element.ViewBox, element.Fit);
		}
		else
		{
			fit = gfx::Matrix::Translate(contentBox.X, contentBox.Y);
		}

		bool transformed = !fit.IsIdentity();
		if (transformed)
		{
			canvas.Save();
			canvas.Concat(fit);
		}

		gfx::Path geometry = *node.Shape;
		geometry.Fill = toGfxFillRule(
			nodeStyle.Get<styles::StyleProperty::FillRule>()
		);

		if (hasFill)
		{
			auto paint = gfx::Paint::Fill(fillColor);
			paint.Opacity = opacity;
			canvas.DrawPath(geometry, paint);
		}

		if (hasStroke)
		{
			auto paint = gfx::Paint::Stroke(strokeColor, strokeWidth);
			paint.Opacity = opacity;
			paint.Cap = toGfxStrokeCap(
				nodeStyle.Get<styles::StyleProperty::StrokeCap>()
			);
			paint.Join = toGfxStrokeJoin(
				nodeStyle.Get<styles::StyleProperty::StrokeJoin>()
			);
			canvas.DrawPath(geometry, paint);
		}

		if (transformed)
		{
			canvas.Restore();
		}
	}

	void paintNode(
		Node& node,
		gfx::Canvas& canvas,
		const Rectangle& cull,
		float x,
		float y,
		float w,
		float h,
		float parentOpacity
	)
	{
		mc_profileFunction();

		const auto& nodeStyle = node.ResolveStyle();
		float effective = parentOpacity *
						  std::clamp(
							  nodeStyle.Get<styles::StyleProperty::Opacity>(),
							  0.0F,
							  1.0F
						  );
		if (effective <= 0.0F)
		{
			return;
		}

		bool hidden = nodeStyle.Get<styles::StyleProperty::Visibility>() ==
					  styles::VisibilityType::Hidden;

		Rectangle box{.X = x, .Y = y, .Width = w, .Height = h};
		NodeSpace space = computeNodeSpace(node, box);

		if (!space.Invertible)
		{
			return;
		}

		if (space.HasTransform)
		{
			canvas.Save();
			canvas.Concat(space.NodeTransform);
		}

		if (!hidden)
		{
			if (const auto* deco = node.ResolveDecoration(w, h))
			{
				paintDecoration(canvas, *deco, box, false, parentOpacity);
			}
		}

		PartRefs refs{};
		refs.HostBox = box;
		refs.ContentBox = contentExtentRect(node, box);

		std::shared_ptr<const mtext::TextLayout> textLayout;
		if (!hidden && node.IsText())
		{
			refs.TextOrigin = contentRect(node, box);
			refs.Align = nodeStyle.Get<styles::StyleProperty::TextAlign>();
			textLayout = mtext::detail::TextLayoutBuilder::ResolveTextLayout(
				nodeStyle,
				std::get<TextElement>(node.Kind).Content,
				refs.TextOrigin.Width,
				true
			);
			refs.Layout = textLayout.get();
		}

		if (!hidden && node.Parts != nullptr)
		{
			paintParts(
				canvas,
				node,
				*node.Parts,
				PartLayer::Behind,
				PartSpace::Host,
				nodeStyle,
				refs,
				&node.PartTransitions,
				static_cast<std::uint64_t>(node.Id),
				effective
			);
		}

		bool scoped = space.Clips || space.Scrolls;
		if (scoped)
		{
			canvas.Save();
			if (space.Clips)
			{
				canvas.ClipRect(box);
			}
			if (space.Scrolls)
			{
				canvas.Translate(-node.ScrollOffset.X, -node.ScrollOffset.Y);
			}
		}

		if (!hidden && node.Parts != nullptr)
		{
			paintParts(
				canvas,
				node,
				*node.Parts,
				PartLayer::Behind,
				PartSpace::Content,
				nodeStyle,
				refs,
				&node.PartTransitions,
				static_cast<std::uint64_t>(node.Id),
				effective
			);
		}

		if (!hidden && node.IsText())
		{
			paintTextContent(
				node,
				canvas,
				refs.TextOrigin,
				textLayout,
				effective
			);
		}

		if (!hidden && node.IsPath())
		{
			paintPathContent(node, canvas, contentRect(node, box), effective);
		}

		Rectangle childCull = narrowCull(cull, space, box, node.ScrollOffset);
		for (auto& child : node.Children)
		{
			child->Paint(canvas, childCull, effective);
		}

		if (node.Ghosts != nullptr)
		{
			for (auto& ghost : node.Ghosts->Children)
			{
				if (ghost == nullptr)
				{
					continue;
				}

				ghost->ResyncZombieGeometry();
				ghost->Paint(canvas, childCull, effective);
			}
		}

		if (!hidden && node.Parts != nullptr)
		{
			paintParts(
				canvas,
				node,
				*node.Parts,
				PartLayer::Above,
				PartSpace::Content,
				nodeStyle,
				refs,
				&node.PartTransitions,
				static_cast<std::uint64_t>(node.Id),
				effective
			);
		}

		if (scoped)
		{
			canvas.Restore();
		}

		if (!hidden && node.Parts != nullptr)
		{
			paintParts(
				canvas,
				node,
				*node.Parts,
				PartLayer::Above,
				PartSpace::Host,
				nodeStyle,
				refs,
				&node.PartTransitions,
				static_cast<std::uint64_t>(node.Id),
				effective
			);
		}

		if (space.HasTransform)
		{
			canvas.Restore();
		}
	}

	void
	Node::Paint(gfx::Canvas& canvas, const Rectangle& cull, float parentOpacity)
	{
		mc_profileFunction();

		if (!SubtreeBounds.IsEmpty() && !SubtreeBounds.Intersects(cull))
		{
			return;
		}

		if (IsTransparent())
		{
			for (auto& child : Children)
			{
				child->Paint(canvas, cull, parentOpacity);
			}
			return;
		}

		paintNode(
			*this,
			canvas,
			cull,
			GetX(),
			GetY(),
			YGNodeLayoutGetWidth(YogaNode),
			YGNodeLayoutGetHeight(YogaNode),
			parentOpacity
		);
	}

	void Node::Print(int depth) const
	{
		std::string indent(static_cast<size_t>(depth * 2), ' ');
		auto kind = NodeKind();

		std::cout << indent << "<" << kind << " node=\"" << Id << "\"";

		if (!ElementId.empty())
		{
			std::cout << " id=\"" << ElementId << "\"";
		}

		if (!Classes.empty())
		{
			std::cout << " class=\"" << Classes << "\"";
		}

		if (!IsTransparent())
		{
			std::cout << " x=" << GetX() << " y=" << GetY()
					  << " w=" << YGNodeLayoutGetWidth(YogaNode)
					  << " h=" << YGNodeLayoutGetHeight(YogaNode);
		}

		if (Key != mc_keyNone)
		{
			std::cout << " key=\"" << Key << "\"";
		}

		if (IsPath())
		{
			const auto& pathNode = std::get<PathElement>(Kind);
			std::cout << " segments="
					  << (Shape != nullptr ? Shape->Segments().size() : 0);
			if (pathNode.ViewBox.has_value())
			{
				std::cout << " viewBox=\"" << pathNode.ViewBox->X << ' '
						  << pathNode.ViewBox->Y << ' '
						  << pathNode.ViewBox->Width << ' '
						  << pathNode.ViewBox->Height << "\"";
			}
		}

		std::cout << ((Children.empty() && kind != "text") ? "/>" : ">")
				  << '\n';

		if (IsText())
		{
			const auto& textNode = std::get<TextElement>(Kind);
			std::cout << indent << "  " << textNode.Content << '\n';
		}

		for (const auto& child : Children)
		{
			child->Print(depth + 1);
		}

		if (kind == "text" || !Children.empty())
		{
			std::cout << indent << "</" << kind << ">" << '\n';
		}
	}

	auto Node::ReconcileChildrenSlow(
		std::vector<std::unique_ptr<Node>> oldChildren,
		std::span<const Element> childElements,
		Node* parent
	) -> std::vector<std::unique_ptr<Node>>
	{
		mc_profileFunction();

		if (parent != nullptr)
		{
			parent->MarkChildrenDirty();
		}

		std::unordered_map<ElementKey, std::unique_ptr<Node>> oldKeyed;
		std::vector<std::unique_ptr<Node>> oldUnkeyed;
		for (auto& child : oldChildren)
		{
			if (child && child->Key != mc_keyNone)
			{
				oldKeyed.emplace(child->Key, std::move(child));
			}
			else if (child)
			{
				oldUnkeyed.push_back(std::move(child));
			}
		}

		std::vector<std::unique_ptr<Node>> newChildren;
		newChildren.reserve(childElements.size());

		size_t unkeyedCursor = 0;
		for (const auto& child : childElements)
		{
			std::unique_ptr<Node> matchedOld;
			if (child.Key != mc_keyNone)
			{
				auto it = oldKeyed.find(child.Key);
				if (it != oldKeyed.end())
				{
					matchedOld = std::move(it->second);
					oldKeyed.erase(it);
				}
				else
				{
					matchedOld = ReviveChild(parent, child);
				}
			}
			else if (unkeyedCursor < oldUnkeyed.size())
			{
				matchedOld = std::move(oldUnkeyed[unkeyedCursor++]);
			}

			auto reconciled = Reconcile(std::move(matchedOld), &child);
			if (reconciled)
			{
				reconciled->Parent = parent;
				reconciled->SiblingOrder = newChildren.size();
				if (reconciled->SubtreeStyleDirty)
				{
					reconciled->MarkStyleUp();
				}
				if (reconciled->SubtreeGeometryDirty)
				{
					reconciled->MarkGeometryUp();
				}
				newChildren.push_back(std::move(reconciled));
			}
		}

		// kill orphans
		for (auto& [K, n] : oldKeyed)
		{
			DetachChild(std::move(n));
		}
		for (size_t i = unkeyedCursor; i < oldUnkeyed.size(); i++)
		{
			DetachChild(std::move(oldUnkeyed[i]));
		}

		return newChildren;
	}

	auto Node::ReconcileChildren(
		std::vector<std::unique_ptr<Node>> old,
		std::span<const Element> kids,
		Node* parent
	) -> std::vector<std::unique_ptr<Node>>
	{
		mc_profileFunction();

		ContextReconcileScope reconcileScope(*useContext(), parent->Id);

		size_t common = std::min(old.size(), kids.size());
		bool aligned = true;
		for (size_t i = 0; i < common; ++i)
		{
			if (!old[i] || old[i]->Key != kids[i].Key)
			{
				aligned = false;
				break;
			}
		}

		if (aligned)
		{
			bool childrenChanged = old.size() != kids.size();
			std::vector<std::unique_ptr<Node>> out;
			out.reserve(kids.size());
			for (size_t i = 0; i < kids.size(); ++i)
			{
				std::unique_ptr<Node> prev;
				if (i < old.size())
				{
					prev = std::move(old[i]);
				}
				else if (kids[i].Key != mc_keyNone)
				{
					prev = ReviveChild(parent, kids[i]);
				}
				auto* prevRaw = prev.get();
				if (auto n = Reconcile(std::move(prev), &kids[i]))
				{
					n->Parent = parent;
					n->SiblingOrder = i;
					if (n.get() != prevRaw)
					{
						childrenChanged = true;
					}
					if (n->SubtreeStyleDirty)
					{
						n->MarkStyleUp();
					}
					if (n->SubtreeGeometryDirty)
					{
						n->MarkGeometryUp();
					}
					out.push_back(std::move(n));
				}
			}
			for (size_t i = kids.size(); i < old.size(); ++i)
			{
				DetachChild(std::move(old[i]));
			}
			if (childrenChanged && parent != nullptr)
			{
				parent->MarkChildrenDirty();
			}
			return out;
		}

		return ReconcileChildrenSlow(std::move(old), kids, parent);
	}

	auto sameComponentType(const Node& node, const Element& element) -> bool
	{
		const auto* current = std::get_if<ComponentElement>(&node.Kind);
		const auto* incoming = std::get_if<ComponentElement>(&element.Node);

		if (current == nullptr || incoming == nullptr)
		{
			return true;
		}

		if (current->Type != incoming->Type)
		{
			return false;
		}

		if (current->Type != 0)
		{
			return true;
		}

		return current->Fn.target_type() == incoming->Fn.target_type();
	}

	auto Node::Reconcile(
		std::unique_ptr<Node> oldNode,
		const Element* newElement
	) -> std::unique_ptr<Node>
	{
		mc_profileFunction();
		if (newElement == nullptr && oldNode == nullptr)
		{
			return nullptr;
		}
		if (newElement == nullptr) // oldNode != nullptr implied
		{
			DetachChild(std::move(oldNode));
			return nullptr;
		}

		if (oldNode == nullptr)
		{
			oldNode = BuildNodeTree(*newElement);
		}
		else if (
			oldNode->Kind.index() != newElement->Node.index() ||
			oldNode->Key != newElement->Key ||
			!sameComponentType(*oldNode, *newElement)
		)
		{
			// the old node may outlive this reconcile as a ghost
			DetachChild(std::move(oldNode));
			oldNode = BuildNodeTree(*newElement);
		}

		if (oldNode->IsText())
		{
			const auto& incoming = std::get<TextElement>(newElement->Node);
			const auto& current = std::get<TextElement>(oldNode->Kind);

			if (current.Content != incoming.Content)
			{
				oldNode->Kind = incoming;
				YGNodeMarkDirty(oldNode->YogaNode);
				oldNode->MarkGeometryUp();
			}

			YGNodeSetMeasureFunc(
				oldNode->YogaNode,
				&mocca::mtext::detail::measureFunc
			);
		}

		if (oldNode->IsPath())
		{
			const auto& incoming = std::get<PathElement>(newElement->Node);
			const auto& current = std::get<PathElement>(oldNode->Kind);

			bool changed = !samePathSource(current, incoming) ||
						   current.ViewBox != incoming.ViewBox ||
						   current.Fit != incoming.Fit;

			if (changed)
			{
				oldNode->Kind = incoming;
				oldNode->Shape = resolvePathGeometry(incoming);
				YGNodeMarkDirty(oldNode->YogaNode);
				oldNode->MarkGeometryUp();
			}

			YGNodeSetMeasureFunc(oldNode->YogaNode, &measurePath);
		}

		oldNode->Events = newElement->Events;
		oldNode->Focus = newElement->Focus;
		oldNode->Parts = newElement->Parts;
		if (oldNode->InView != newElement->InView)
		{
			oldNode->InView = newElement->InView;
			auto* surface = useContext()->_currentSurface;
			if (!oldNode->InView)
			{
				if (oldNode->InViewVisible)
				{
					oldNode->InViewVisible = false;
					oldNode->SetState(ElementState::InView, false);
				}
				oldNode->InViewTracked = false;
			}
			else if (surface != nullptr)
			{
				surface->TrackInView(oldNode.get());
				surface->MarkInViewDirty();
			}
		}
		if (oldNode->Parts != nullptr || !oldNode->PartTransitions.empty())
		{
			oldNode->MarkHasPartsUp();
		}
		bool sheetsDirty = false;
		if (oldNode->ElementId != newElement->Id)
		{
			oldNode->ElementId = newElement->Id;
			sheetsDirty = true;
		}
		if (oldNode->Classes != newElement->Class)
		{
			oldNode->Classes = newElement->Class;
			sheetsDirty = true;
		}
		if (!sameA11y(oldNode->A11y, newElement->A11y))
		{
			oldNode->A11y = newElement->A11y;
			if (auto* surface = useContext()->_currentSurface;
				surface != nullptr)
			{
				surface->MarkA11yDirty();
			}
		}
		if (!(oldNode->InlineStyle == newElement->Style))
		{
			if (!oldNode->RuntimeStyle.Empty())
			{
				for (const auto& entry : newElement->Style.Entries())
				{
					oldNode->RuntimeStyle.Remove(entry.Prop);
				}
				bool hasValues = false;
				for (const auto& entry : oldNode->RuntimeStyle.Entries())
				{
					if (entry.Prop != styles::StyleProperty::Transition)
					{
						hasValues = true;
						break;
					}
				}
				if (!hasValues)
				{
					oldNode->RuntimeStyle.Clear();
				}
			}
			oldNode->InlineStyle = newElement->Style;
			oldNode->Declared.Assign(oldNode->InlineStyle);
			oldNode->StyleDirty = true;
			oldNode->MarkStyleUp();
			oldNode->DepGroups = oldNode->Declared.DependentGroups();
			sheetsDirty = true;
		}

		if (sheetsDirty)
		{
			if (auto* surface = useContext()->_currentSurface;
				surface != nullptr)
			{
				surface->MarkStyleSheetsStale(oldNode->Id);
			}
		}

		if (oldNode->IsComponent())
		{
			if (const auto* comp =
					std::get_if<ComponentElement>(&newElement->Node))
			{
				oldNode->Kind = ComponentElement{
					.Fn = comp->Fn,
					.Props = comp->Props,
					.Name = comp->Name,
					.Type = comp->Type,
				};
			}
		}

		if (newElement->Ref != nullptr)
		{
			newElement->Ref->_id = oldNode->Id;
			newElement->Ref->_surface = useContext()->_currentSurface;
			newElement->Ref->_node = oldNode.get();
		}

		std::optional<Element> produced;
		std::span<const Element> kids;

		if (const auto* box = std::get_if<BoxElement>(&newElement->Node))
		{
			kids = box->Children;
		}
		else if (
			const auto* frag = std::get_if<FragmentElement>(&newElement->Node)
		)
		{
			kids = frag->Children;
		}
		else if (
			const auto* comp = std::get_if<ComponentElement>(&newElement->Node)
		)
		{
			produced.emplace(
				Element::Render(comp->Fn, comp->Props, oldNode->Id)
			);
			kids = std::span<const Element>(&*produced, 1);
		}

		oldNode->Children = ReconcileChildren(
			std::move(oldNode->Children),
			kids,
			oldNode.get()
		);

		return oldNode;
	}

	auto layoutRect(const Node& n) -> Rectangle
	{
		return {
			.X = n.GetX(),
			.Y = n.GetY(),
			.Width = YGNodeLayoutGetWidth(n.YogaNode),
			.Height = YGNodeLayoutGetHeight(n.YogaNode),
		};
	}

	auto hitTestImpl(Node* node, float x, float y) -> Node*
	{
		if (node == nullptr)
		{
			return nullptr;
		}

		Vector2 parentPoint = {.X = x, .Y = y};

		if (!node->SubtreeBounds.Contains(parentPoint))
		{
			return nullptr;
		}

		const auto& style = node->ResolveStyle();
		bool hidden = style.Get<styles::StyleProperty::Visibility>() ==
					  styles::VisibilityType::Hidden;
		bool ignoresPointer =
			style.Get<styles::StyleProperty::PointerEvents>() ==
			styles::PointerEventsType::None;

		Rectangle box{};
		if (!node->IsTransparent())
		{
			box = layoutRect(*node);
		}

		NodeSpace space = computeNodeSpace(*node, box);
		if (!space.Invertible)
		{
			return nullptr;
		}

		Vector2 localPoint = space.ParentToLocal.MapPoint(parentPoint);
		bool inside = !node->IsTransparent() && !hidden && !ignoresPointer &&
					  box.Contains(localPoint);

		auto childPoint =
			mapPointToChild(space, box, node->ScrollOffset, parentPoint);
		if (!childPoint)
		{
			return nullptr;
		}

		for (auto& child : std::views::reverse(node->Children))
		{
			if (Node* hit =
					hitTestImpl(child.get(), childPoint->X, childPoint->Y))
			{
				return hit;
			}
		}

		return inside ? node : nullptr;
	}

	auto Node::HitTest(Node* root, float x, float y) -> Node*
	{
		mc_profileFunction();
		return hitTestImpl(root, x, y);
	}

	auto Node::FindNodeById(Node* root, NodeId id) -> Node*
	{
		if (useContext() == nullptr)
		{
			return nullptr;
		}

		return useContext()->FindNodeById(id);
	}

	auto Node::HasClass(std::string_view name) const -> bool
	{
		if (name.empty() || Classes.empty())
		{
			return false;
		}

		std::size_t pos = 0;
		while (pos <= Classes.size())
		{
			std::size_t end = Classes.find(' ', pos);
			if (end == std::string::npos)
			{
				end = Classes.size();
			}

			if (std::string_view(Classes).substr(pos, end - pos) == name)
			{
				return true;
			}

			if (end == Classes.size())
			{
				break;
			}

			pos = end + 1;
		}

		return false;
	}

	auto Node::Matches(const Selector& selector) const -> bool
	{
		return selector.Matches(*this);
	}

	auto Node::MatchesPart(const Part& part, const Selector& selector) const
		-> bool
	{
		return selector.MatchesPart(*this, part);
	}

	auto Node::FindPart(ElementKey name) const -> const Part*
	{
		if (Parts == nullptr)
		{
			return nullptr;
		}

		for (const Part& part : *Parts)
		{
			if (part.Name == name)
			{
				return &part;
			}

			for (const Part& nested : part.Parts)
			{
				if (nested.Name == name)
				{
					return &nested;
				}
			}
		}

		return nullptr;
	}

	auto Node::HasState(std::string_view name) const -> bool
	{
		if (name.empty())
		{
			return false;
		}

		if (auto built = stateFromName(name); built != ElementState::None)
		{
			return HasStates(stateMask(built));
		}

		if (CustomStates.empty())
		{
			return false;
		}

		auto hash = detail::hashString(name);
		return std::ranges::find(CustomStates, hash) != CustomStates.end();
	}

	void Node::SetState(ElementState state, bool on)
	{
		std::uint32_t before = States;

		if (on)
		{
			States |= stateMask(state);
		}
		else
		{
			States &= ~stateMask(state);
		}

		if (States != before)
		{
			StyleDirty = true;
			MarkStyleUp();
			if (Surface != nullptr)
			{
				Surface->MarkStyleSheetsDirty(Id);
			}
		}
	}

	void Node::SetState(std::string_view name, bool on)
	{
		if (name.empty())
		{
			return;
		}

		if (auto built = stateFromName(name); built != ElementState::None)
		{
			SetState(built, on);
			return;
		}

		auto hash = detail::hashString(name);
		auto it = std::ranges::find(CustomStates, hash);

		if (!on)
		{
			if (it != CustomStates.end())
			{
				CustomStates.erase(it);
				StyleDirty = true;
				MarkStyleUp();
				if (Surface != nullptr)
				{
					Surface->MarkStyleSheetsDirty(Id);
				}
			}
			return;
		}

		if (it == CustomStates.end())
		{
			CustomStates.push_back(hash);
			StyleDirty = true;
			MarkStyleUp();
			if (Surface != nullptr)
			{
				Surface->MarkStyleSheetsDirty(Id);
			}
		}
	}

	auto Node::PreviousSibling() const -> Node*
	{
		if (Parent == nullptr)
		{
			return nullptr;
		}

		Node* previous = nullptr;
		for (const auto& child : Parent->Children)
		{
			if (child.get() == this)
			{
				return previous;
			}

			previous = child.get();
		}

		return nullptr;
	}

	auto Node::NextSibling() const -> Node*
	{
		if (Parent == nullptr)
		{
			return nullptr;
		}

		bool found = false;
		for (const auto& child : Parent->Children)
		{
			if (found)
			{
				return child.get();
			}

			found = child.get() == this;
		}

		return nullptr;
	}

	auto Node::SiblingIndex() const -> std::ptrdiff_t
	{
		if (Parent == nullptr)
		{
			return -1;
		}

		std::ptrdiff_t index = 0;
		for (const auto& child : Parent->Children)
		{
			if (child.get() == this)
			{
				return index;
			}

			index++;
		}

		return -1;
	}

	auto Node::Closest(const Selector& selector) -> Node*
	{
		for (Node* node = this; node != nullptr; node = node->Parent)
		{
			if (node->Matches(selector))
			{
				return node;
			}
		}

		return nullptr;
	}

	auto Node::QuerySelector(const Selector& selector) -> Node*
	{
		for (const auto& child : Children)
		{
			if (child == nullptr)
			{
				continue;
			}

			if (child->Matches(selector))
			{
				return child.get();
			}

			if (auto* found = child->QuerySelector(selector); found != nullptr)
			{
				return found;
			}
		}

		return nullptr;
	}

	auto Node::QuerySelectorAll(const Selector& selector) const
		-> std::vector<Node*>
	{
		std::vector<Node*> out;
		for (const auto& child : Children)
		{
			if (child == nullptr)
			{
				continue;
			}

			if (child->Matches(selector))
			{
				out.push_back(child.get());
			}

			auto nested = child->QuerySelectorAll(selector);
			out.insert(out.end(), nested.begin(), nested.end());
		}

		return out;
	}

	auto Node::FindById(Node* root, std::string_view elementId) -> Node*
	{
		if (root == nullptr || elementId.empty())
		{
			return nullptr;
		}

		if (root->ElementId == elementId)
		{
			return root;
		}

		for (const auto& child : root->Children)
		{
			if (auto* found = FindById(child.get(), elementId);
				found != nullptr)
			{
				return found;
			}
		}

		return nullptr;
	}
}
