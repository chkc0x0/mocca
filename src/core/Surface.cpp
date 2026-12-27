#include "core/Surface.h"
#include <algorithm>
#include <optional>
#include <ranges>
#include "a11y/Snapshot.h"
#include "core/Application.h"
#include "core/HookStore.h"
#include "input/Scroll.h"
#include "input/Dispatch.h"
#include "input/InputTypes.h"
#include "core/Logger.h"
#include "gfx/TextureRegistry.h"
#include "style/ComputedStyle.h"
#include "style/StyleProperty.h"
#include "style/StyleStore.h"
#include "text/TextPreflight.h"
#include "text/TextResolve.h"
#include "text/TextShaper.h"
#include "utils/ScopedProfiler.h"
#include "yoga/YGNode.h"
#include "yoga/YGNodeLayout.h"
#include "yoga/YGValue.h"
#include <cmath>

#define mc_scrollStep 16

namespace mocca
{
	constexpr int TextureConsumerGrace = 4;

	static void FireFocusEvent(
		const std::shared_ptr<EventView>& events,
		EventType type,
		FocusReason reason
	)
	{
		if (events == nullptr)
		{
			return;
		}

		FocusEvent ev{.Reason = reason};
		events->Call(type, ev);
	}

	static auto IsPrunedForFocus(const detail::Node& node) -> bool
	{
		if (node.ResolveStyle().Get<styles::StyleProperty::Visibility>() ==
			styles::VisibilityType::Hidden)
		{
			return true;
		}

		for (const auto* n = &node; n != nullptr; n = n->Parent)
		{
			if (n->ResolveStyle().Get<styles::StyleProperty::Display>() ==
				styles::DisplayType::None)
			{
				return true;
			}

			if (n->A11y != nullptr && n->A11y->Hidden)
			{
				return true;
			}
		}

		return false;
	}

	static auto IsA11yDisabled(const detail::Node& node) -> bool
	{
		return node.A11y != nullptr && node.A11y->Disabled;
	}

	static auto A11yRoleOf(const detail::Node& node) -> aria::Role
	{
		for (const auto* n = &node; n != nullptr; n = n->Parent)
		{
			if (n->A11y != nullptr)
			{
				return n->A11y->Role;
			}
		}

		return aria::Role::None;
	}

	static auto IsActivatable(const detail::Node& node) -> bool
	{
		auto role = A11yRoleOf(node);
		if (aria::isTextInputRole(role))
		{
			return false;
		}

		for (const auto* n = &node; n != nullptr; n = n->Parent)
		{
			if (n->Events != nullptr && n->Events->Has(EventType::Activate))
			{
				return true;
			}
		}

		return aria::isInteractiveRole(role);
	}

	static auto IsFocusable(const detail::Node& node) -> bool
	{
		return node.Focus != FocusMode::None && !IsPrunedForFocus(node) &&
			   !IsA11yDisabled(node);
	}

	static auto IsTabStop(const detail::Node& node) -> bool
	{
		return node.Focus == FocusMode::Tab && !IsPrunedForFocus(node) &&
			   !IsA11yDisabled(node);
	}

	static auto NearestFocusable(detail::Node* node) -> detail::Node*
	{
		for (auto* n = node; n != nullptr; n = n->Parent)
		{
			if (IsFocusable(*n))
			{
				return n;
			}
		}

		return nullptr;
	}

	static auto NearestCursor(detail::Node* node) -> CursorShapeType
	{
		for (auto* n = node; n != nullptr; n = n->Parent)
		{
			auto cur =
				n->ResolveStyle().Get<styles::StyleProperty::CursorShape>();
			if (cur != CursorShapeType::Default)
			{
				return cur;
			}
		}

		return CursorShapeType::Default;
	}

	static void
	CollectPreorder(detail::Node* node, std::vector<detail::Node*>& out)
	{
		out.push_back(node);
		for (auto& child : node->Children)
		{
			CollectPreorder(child.get(), out);
		}
	}

	auto Surface::AllocateZOrder() -> uint64_t
	{
		static uint64_t counter = 0;
		return ++counter;
	}

	auto Surface::_dismissFlag(SurfaceFlags::FlagType flag, bool fallback) const
		-> bool
	{
		constexpr auto Mask = SurfaceFlags::DismissOnEscape |
							  SurfaceFlags::DismissOnOutsidePress |
							  SurfaceFlags::DismissOnScroll;
		if ((_desc.Flags & Mask) == 0)
		{
			return fallback;
		}

		return (_desc.Flags & flag) != 0;
	}

	auto Surface::_orderedChildren() const -> std::vector<Surface*>
	{
		std::vector<Surface*> ordered;
		ordered.reserve(_children.size());
		for (const auto& child : _children)
		{
			if (child->GetState() != SurfaceState::Dead)
			{
				ordered.push_back(child.get());
			}
		}

		std::stable_sort(
			ordered.begin(),
			ordered.end(),
			[](const Surface* a, const Surface* b) -> bool
			{
				if (a->GetLayer() != b->GetLayer())
				{
					return a->GetLayer() < b->GetLayer();
				}
				return a->GetZOrder() < b->GetZOrder();
			}
		);

		return ordered;
	}

	auto Surface::GetTopmostChild() const -> Surface*
	{
		auto ordered = _orderedChildren();
		for (auto it = ordered.rbegin(); it != ordered.rend(); ++it)
		{
			if ((*it)->GetState() == SurfaceState::Alive)
			{
				return *it;
			}
		}

		return nullptr;
	}

	auto Surface::FindTopmostDismissible() -> Surface*
	{
		auto ordered = _orderedChildren();
		for (auto it = ordered.rbegin(); it != ordered.rend(); ++it)
		{
			auto* child = *it;
			if (child->GetState() != SurfaceState::Alive)
			{
				continue;
			}

			if (auto* nested = child->FindTopmostDismissible())
			{
				return nested;
			}
			if (child->DismissOnEscape())
			{
				return child;
			}
		}

		return nullptr;
	}

	auto Surface::_topmostModalChild() const -> Surface*
	{
		auto ordered = _orderedChildren();
		for (auto it = ordered.rbegin(); it != ordered.rend(); ++it)
		{
			auto* child = *it;
			if (child->GetState() == SurfaceState::Alive &&
				!child->IsPlatformBacked() && child->IsModal())
			{
				return child;
			}
		}

		return nullptr;
	}

	void Surface::_dismissScrollLayers()
	{
		for (auto& child : _children)
		{
			if (child->GetState() != SurfaceState::Alive)
			{
				continue;
			}

			if (child->DismissOnScroll() && !child->IsModal())
			{
				child->RequestClose(SurfaceCloseReason::Scroll);
				continue;
			}

			child->_dismissScrollLayers();
		}
	}

	auto Surface::_focusChainContains(const Surface* surface) const -> bool
	{
		for (auto* s = _focusSurface; s != nullptr; s = s->_focusSurface)
		{
			if (s == surface)
			{
				return true;
			}
		}

		return false;
	}

	void Surface::_setFocusSurface(Surface* surface)
	{
		if (_focusSurface == surface)
		{
			return;
		}

		if (surface != nullptr)
		{
			if (_focusSurface == nullptr)
			{
				_savedFocusedNode = _focusedNode;
			}
			_focusSurface = surface;
			return;
		}

		_focusSurface = nullptr;

		auto saved = _savedFocusedNode;
		_savedFocusedNode = 0;
		if (saved != 0 && saved != _focusedNode &&
			detail::Node::FindNodeById(_root.get(), saved) != nullptr)
		{
			FocusNode(saved, FocusReason::Programmatic, true);
		}
	}

	void Surface::SetFrame(Rectangle frame)
	{
		if (_desc.X == frame.X && _desc.Y == frame.Y &&
			_desc.Width == frame.Width && _desc.Height == frame.Height)
		{
			return;
		}

		_desc.X = frame.X;
		_desc.Y = frame.Y;
		_desc.Width = frame.Width;
		_desc.Height = frame.Height;
		_relayout = true;
		if (_root != nullptr)
		{
			_root->MarkGeometryUp();
		}
		RequestRepaint();
		MarkDirty();
		MarkA11yDirty();
	}

	void Surface::SetLayer(int layer)
	{
		if (_desc.Layer == layer)
		{
			return;
		}

		_desc.Layer = layer;
		RequestRepaint();
		if (_desc.Parent != nullptr)
		{
			_desc.Parent->RequestRepaint();
			_desc.Parent->MarkDirty();
		}
	}

	void Surface::Raise()
	{
		auto* parent = _desc.Parent;
		if (parent == nullptr)
		{
			return;
		}

		Surface* above = nullptr;
		for (const auto& child : parent->_children)
		{
			if (child.get() == this ||
				child->GetState() != SurfaceState::Alive ||
				child->GetLayer() != GetLayer())
			{
				continue;
			}

			if (child->GetZOrder() > _zOrder &&
				(above == nullptr || child->GetZOrder() < above->GetZOrder()))
			{
				above = child.get();
			}
		}

		if (above != nullptr)
		{
			std::swap(_zOrder, above->_zOrder);
		}

		parent->RequestRepaint();
		parent->MarkDirty();
	}

	void Surface::Lower()
	{
		auto* parent = _desc.Parent;
		if (parent == nullptr)
		{
			return;
		}

		Surface* below = nullptr;
		for (const auto& child : parent->_children)
		{
			if (child.get() == this ||
				child->GetState() != SurfaceState::Alive ||
				child->GetLayer() != GetLayer())
			{
				continue;
			}

			if (child->GetZOrder() < _zOrder &&
				(below == nullptr || child->GetZOrder() > below->GetZOrder()))
			{
				below = child.get();
			}
		}

		if (below != nullptr)
		{
			std::swap(_zOrder, below->_zOrder);
		}

		parent->RequestRepaint();
		parent->MarkDirty();
	}

	void Surface::BringToFront()
	{
		auto* parent = _desc.Parent;
		if (parent == nullptr)
		{
			return;
		}

		int topLayer = _desc.Layer;
		for (const auto& child : parent->_children)
		{
			if (child.get() != this && child->GetState() == SurfaceState::Alive)
			{
				topLayer = std::max(topLayer, child->GetLayer());
			}
		}

		_desc.Layer = topLayer;
		_zOrder = AllocateZOrder();

		parent->RequestRepaint();
		parent->MarkDirty();
	}

	Surface::~Surface()
	{
		_a11y.reset();

		if (Application::main != nullptr && _root != nullptr)
		{
			useContext()->_store->RemoveComponent(_root.get());
		}

		if (Application::main != nullptr)
		{
			for (auto& ghost : _zombies)
			{
				if (ghost != nullptr)
				{
					ghost->KillZombie();
				}
			}
		}

		_zombies.clear();

		if (Application::main != nullptr && IsPlatformBacked())
		{
			std::erase(Application::main->_platformSurfaces, this);
		}

		if (_target != nullptr)
		{

			if (Application::main != nullptr)
			{
				Application::main->FlushRender();
			}

			_target.reset();
		}

		if (Application::main != nullptr)
		{
			Application::main->Textures().ReleaseConsumerSurface(this);
		}
	}

	auto Surface::_findSurfaceWithRootComponent(detail::NodeId id) -> Surface*
	{
		if (IsRootComponent(id))
		{
			return this;
		}

		for (auto& child : _children)
		{
			if (child != nullptr)
			{
				if (auto* found = child->_findSurfaceWithRootComponent(id))
				{
					return found;
				}
			}
		}

		return nullptr;
	}

	void Surface::UpdateTree(double dt)
	{
		mc_profileFunction();

		if (_rootComponentId == 0)
		{
			_rootComponentId =
				detail::nextNodeId.fetch_add(1, std::memory_order_relaxed);
		}
		std::shared_ptr<EventView> focusedEvents;
		if (auto* focused =
				detail::Node::FindNodeById(_root.get(), _focusedNode))
		{
			focusedEvents = focused->Events;
		}

		auto tree = Element::Render(_desc.Root, _rootComponentId);
		_root = detail::Node::Reconcile(std::move(_root), &tree);
		_preflightWholeTree = true;

		if (!_root)
		{
			return;
		}

		_rootId = _root->Id;

		if (detail::Node::FindNodeById(_root.get(), _hoveredNode) == nullptr)
		{
			_hoveredNode = 0;
			_updateCursor(nullptr);
		}

		if (_focusedNode != 0)
		{
			auto* focused =
				detail::Node::FindNodeById(_root.get(), _focusedNode);
			if (focused == nullptr)
			{
				FireFocusEvent(
					focusedEvents,
					EventType::Blur,
					FocusReason::Programmatic
				);
				_focusedNode = 0;
			}
			else if (focused->Focus == FocusMode::None)
			{
				ClearFocus();
			}
		}
		for (auto it = _pointerCaptures.begin(); it != _pointerCaptures.end();)
		{
			if (it->second == 0 ||
				detail::Node::FindNodeById(_root.get(), it->second) == nullptr)
			{
				it = _pointerCaptures.erase(it);
			}
			else
			{
				++it;
			}
		}
		if (_spaceActivateNode != 0 &&
			detail::Node::FindNodeById(_root.get(), _spaceActivateNode) ==
				nullptr)
		{
			_spaceActivateNode = 0;
		}

		_advanceAnimations(dt);
	}

	void Surface::_updateDirtyComponents(
		const std::vector<detail::NodeId>& components,
		double dt
	)
	{
		mc_profileFunction();
		if (_root == nullptr)
		{
			return;
		}

		for (detail::NodeId id : components)
		{
			if (id == _rootComponentId || id == _rootId)
			{
				auto tree =
					mocca::Element::Render(_desc.Root, _rootComponentId);
				_root = detail::Node::Reconcile(std::move(_root), &tree);
				if (_root)
				{
					_rootId = _root->Id;
				}
				_preflightWholeTree = true;
				continue;
			}

			detail::Node* node = detail::Node::FindNodeById(_root.get(), id);
			if (node == nullptr || !node->IsComponent())
			{
				continue;
			}

			auto& comp = std::get<ComponentElement>(node->Kind);
			std::optional<mocca::Element> produced;
			produced.emplace(
				mocca::Element::Render(comp.Fn, comp.Props, node->Id)
			);
			detail::passStyleDown(*produced, node->InlineStyle);
			detail::passSheetDown(*produced, node->Sheet);

			node->Children = detail::Node::ReconcileChildren(
				std::move(node->Children),
				std::span<const mocca::Element>(&*produced, 1),
				node
			);

			_preflightRoots.push_back(node->Id);
		}

		_advanceAnimations(dt);
	}

	void Surface::_preflightText()
	{
		if (_root == nullptr)
		{
			return;
		}

		std::vector<detail::NodeId> roots = std::move(_preflightRoots);
		_preflightRoots.clear();

		std::vector<detail::Node*> stack;
		if (_preflightWholeTree)
		{
			_preflightWholeTree = false;
			stack.push_back(_root.get());
		}
		for (detail::NodeId id : roots)
		{
			if (auto* node = detail::Node::FindNodeById(_root.get(), id))
			{
				stack.push_back(node);
			}
		}

		std::vector<mtext::detail::PreflightRun> runs;

		while (!stack.empty())
		{
			auto* node = stack.back();
			stack.pop_back();

			if (node->IsText())
			{
				const auto& content = std::get<TextElement>(node->Kind).Content;
				const auto& style = node->ResolveStyle();
				uint64_t stamp =
					mtext::detail::TextPreflight::Stamp(content, style);

				if (stamp != node->TextStamp && !content.empty() &&
					!mtext::detail::TextPreflight::Known(stamp))
				{
					runs.push_back(
						mtext::detail::PreflightRun{
							.Stamp = stamp,
							.Content = content,
							.Style =
								mtext::detail::resolveTextLayoutStyle(style),
						}
					);
				}

				node->TextStamp = stamp;
			}

			for (auto& child : node->Children)
			{
				stack.push_back(child.get());
			}
		}

		if (!runs.empty())
		{
			mtext::detail::TextPreflight::Run(std::move(runs));
		}
	}

	void Surface::TrackInView(detail::Node* node)
	{
		if (node == nullptr || node->InViewTracked)
		{
			return;
		}
		node->InViewTracked = true;
		_inViewNodes.push_back(node->Id);
	}

	void Surface::MarkInViewDirty()
	{
		if (_inViewDirty)
		{
			return;
		}
		_inViewDirty = true;
		for (auto& child : _children)
		{
			if (child != nullptr && child->GetState() == SurfaceState::Alive)
			{
				child->MarkInViewDirty();
			}
		}
	}

	void Surface::_updateInView()
	{
		mc_profileFunction();
		_inViewDirty = false;

		if (_root == nullptr)
		{
			_inViewNodes.clear();
			return;
		}

		for (std::size_t i = 0; i < _inViewNodes.size();)
		{
			auto* node =
				detail::Node::FindNodeById(_root.get(), _inViewNodes[i]);
			if (node == nullptr || !node->InView ||
				node->Life != detail::NodeLife::Alive)
			{
				if (node != nullptr)
				{
					node->InViewTracked = false;
					if (node->InViewVisible)
					{
						node->InViewVisible = false;
						node->SetState(ElementState::InView, false);
					}
				}
				_inViewNodes[i] = _inViewNodes.back();
				_inViewNodes.pop_back();
				continue;
			}

			bool visible =
				detail::computeNodeInView(*node, this, *node->InView);
			if (node->InView->Once && node->InViewVisible)
			{
				visible = true;
			}
			if (visible != node->InViewVisible)
			{
				node->InViewVisible = visible;
				node->SetState(ElementState::InView, visible);
			}
			++i;
		}
	}

	void Surface::_applyStyleSheets()
	{
		mc_profileFunction();

		if (_root == nullptr)
		{
			_sheetsFullDirty = false;
			_styleDirtyNodes.clear();
			_refreshZombieRules();
			return;
		}

		const Application* app = Application::main;
		const styles::StyleSheetList* appSheets = app != nullptr
													  ? &app->StyleSheets()
													  : nullptr;

		auto resolveNode = [&](detail::Node* node) -> void
		{
			styles::StyleList declared = node->InlineStyle;
			styles::SheetScope::ResolveInto(declared, *node);
			if (appSheets != nullptr)
			{
				appSheets->ResolveInto(declared, *node);
			}
			_desc.Sheets.ResolveInto(declared, *node);

			if (node->Declared.Assign(declared))
			{
				node->StyleDirty = true;
				node->MarkStyleUp();
				node->DepGroups = node->Declared.DependentGroups();
			}

			if (node->Parts != nullptr || !node->PartTransitions.empty())
			{
				node->StyleDirty = true;
				node->MarkStyleUp();
			}
		};

		auto resolveSubtree = [&](detail::Node* from) -> void
		{
			std::vector<detail::Node*> stack;
			stack.push_back(from);

			while (!stack.empty())
			{
				detail::Node* node = stack.back();
				stack.pop_back();

				resolveNode(node);

				for (auto& child : node->Children)
				{
					stack.push_back(child.get());
				}
			}
		};

		bool structural = (appSheets != nullptr && appSheets->Structural()) ||
						  _desc.Sheets.Structural();

		if (_sheetsFullDirty || structural)
		{
			resolveSubtree(_root.get());
			_styleDirtyNodes.clear();
		}
		else if (!_styleDirtyNodes.empty())
		{
			std::vector<detail::NodeId> ids = std::move(_styleDirtyNodes);
			_styleDirtyNodes.clear();

			std::ranges::sort(ids);
			ids.erase(std::unique(ids.begin(), ids.end()), ids.end());

			for (detail::NodeId id : ids)
			{
				detail::Node* node =
					detail::Node::FindNodeById(_root.get(), id);
				if (node == nullptr)
				{
					continue;
				}

				bool covered = false;
				for (auto* parent = node->Parent; parent != nullptr;
					 parent = parent->Parent)
				{
					if (std::ranges::binary_search(ids, parent->Id))
					{
						covered = true;
						break;
					}
				}

				if (!covered)
				{
					resolveSubtree(node);
				}
			}
		}

		_sheetsFullDirty = false;
		_appSheetsVersion = appSheets != nullptr ? appSheets->Version() : 0;
		_sheetsVersion = _desc.Sheets.Version();
		_refreshZombieRules();
	}

	auto Surface::_inheritedStyle() const -> const styles::ComputedStyle*
	{
		auto* parent = _desc.Parent;
		if (parent == nullptr)
		{
			return nullptr;
		}

		detail::Node* base = nullptr;

		if (parent->_root != nullptr)
		{
			if (_desc.Context.Anchor != 0)
			{
				base = detail::Node::FindNodeById(
					parent->_root.get(),
					_desc.Context.Anchor
				);
			}

			if (base == nullptr)
			{
				base = parent->_root.get();
			}
		}

		return base != nullptr ? &base->ResolveStyle() : nullptr;
	}

	void Surface::_syncStyleSheets()
	{
		const Application* app = Application::main;
		std::uint64_t appSheetVersion = app != nullptr
											? app->StyleSheets().Version()
											: 0;

		bool stale = _sheetsFullDirty || !_styleDirtyNodes.empty() ||
					 appSheetVersion != _appSheetsVersion ||
					 _desc.Sheets.Version() != _sheetsVersion;

		if (stale)
		{
			_applyStyleSheets();
		}
	}

	void Surface::_ensureRootYogaNode()
	{
		if (_root->YogaNode != nullptr || !_root->IsTransparent())
		{
			return;
		}

		_root->YogaNode = YGNodeNew();
		YGNodeSetContext(_root->YogaNode, _root.get());
		_root->YogaDirty = true;
	}

	void Surface::_layoutTree(bool surfaceResized)
	{
		_root->BuildYogaTree();

		if (YGNodeIsDirty(_root->YogaNode) || surfaceResized)
		{
			mc_profileScope("YGNodeCalculateLayout");

			float availableWidth = IsAutomaticSize() ? YGUndefined
													 : _desc.Width;
			float availableHeight = IsAutomaticSize() ? YGUndefined
													  : _desc.Height;

			YGNodeCalculateLayout(
				_root->YogaNode,
				availableWidth,
				availableHeight,
				static_cast<YGDirection>(
					static_cast<int>(
						_root->ResolveStyle()
							.Get<styles::StyleProperty::LayoutDirection>()
					) +
					1
				)
			);
		}

		if (IsAutomaticSize())
		{
			float width = YGNodeLayoutGetWidth(_root->YogaNode);
			float height = YGNodeLayoutGetHeight(_root->YogaNode);

			if (!std::isnan(width))
			{
				_desc.Width = width;
			}

			if (!std::isnan(height))
			{
				_desc.Height = height;
			}
		}

		_root->UpdateSubtreeBounds();
		detail::reclampScrollOffsets(_root.get());
	}

	void Surface::_advanceFlipShifts(double dt)
	{
		bool anyActive = false;
		bool flipChanged = _root->AdvanceFlips(
			dt,
			_layoutAnimating || _resizedThisPass,
			anyActive
		);

		_flipsActive = anyActive;

		if (flipChanged)
		{
			_root->UpdateSubtreeBounds();
		}

		if (anyActive)
		{
			MarkAnimating();
		}
	}

	void Surface::SetNodeUnitDeps(detail::NodeId id, std::uint8_t deps)
	{
		if ((deps & styles::ViewportDependencyMask) != 0)
		{
			_viewportNodes.insert(id);
		}
		else
		{
			_viewportNodes.erase(id);
		}

		if ((deps & styles::RootDependencyMask) != 0)
		{
			_rootNodes.insert(id);
		}
		else
		{
			_rootNodes.erase(id);
		}
	}

	void Surface::_invalidateUnitNodes(
		std::unordered_set<detail::NodeId>& nodes,
		std::uint8_t mask
	)
	{
		for (auto it = nodes.begin(); it != nodes.end();)
		{
			detail::Node* node = detail::Node::FindNodeById(_root.get(), *it);
			if (node == nullptr)
			{
				it = nodes.erase(it);
				continue;
			}

			if ((node->UnitDeps & mask) != 0)
			{
				node->StyleDirty = true;
				node->MarkStyleUp();
				_relayout = true;
			}
			++it;
		}
	}

	void Surface::_trackRootBasis()
	{
		if (_root == nullptr)
		{
			return;
		}

		const auto& rootStyle = _root->ResolveStyle();
		float rootSize = rootStyle.Inherited.FontSize.Value;
		auto rootFont =
			mtext::detail::TextShaper::ResolveFontMetrics(rootStyle, rootSize);
		rootFont.LineHeight = styles::detail::resolveUsedLineHeight(
			rootStyle.Inherited.LineHeight,
			rootFont,
			rootSize
		);

		if (rootSize == _rootFontSize && rootFont == _rootFont &&
			rootFont.LineHeight == _rootLineHeight)
		{
			return;
		}

		_rootFontSize = rootSize;
		_rootFont = rootFont;
		_rootLineHeight = rootFont.LineHeight;
		_invalidateUnitNodes(_rootNodes, styles::RootDependencyMask);
	}

	void Surface::_advanceAnimations(double dt)
	{
		_layoutAnimating = false;

		const styles::ComputedStyle* inherited = _inheritedStyle();

		_syncStyleSheets();

		if (_desc.Width != _viewportWidth || _desc.Height != _viewportHeight)
		{
			_viewportWidth = _desc.Width;
			_viewportHeight = _desc.Height;
			_invalidateUnitNodes(
				_viewportNodes,
				styles::ViewportDependencyMask
			);
		}

		_root->ComputeStyle(
			inherited != nullptr
				? *inherited
				: styles::detail::styleStore().Resolve(styles::DefaultStyleId),
			dt,
			0
		);
		_trackRootBasis();

		_preflightText();
		_ensureRootYogaNode();

		bool surfaceResized = _hasLayoutSize &&
							  (_desc.Width != _lastLayoutWidth ||
							   _desc.Height != _lastLayoutHeight);
		float layoutWidthBefore = _desc.Width;
		float layoutHeightBefore = _desc.Height;
		bool geometryDirty = _root->SubtreeGeometryDirty;

		if (geometryDirty)
		{
			_layoutTree(surfaceResized);
		}

		bool autoResized = _desc.Width != layoutWidthBefore ||
						   _desc.Height != layoutHeightBefore;
		if (autoResized && !_viewportNodes.empty() &&
			(_desc.Width != _viewportWidth || _desc.Height != _viewportHeight))
		{
			_viewportWidth = _desc.Width;
			_viewportHeight = _desc.Height;
			_invalidateUnitNodes(
				_viewportNodes,
				styles::ViewportDependencyMask
			);
			if (_root->SubtreeStyleDirty)
			{
				_root->ComputeStyle(
					inherited != nullptr ? *inherited
										 : styles::detail::styleStore().Resolve(
											   styles::DefaultStyleId
										   ),
					dt,
					0
				);
				_trackRootBasis();
				_preflightText();
				_ensureRootYogaNode();
				_layoutTree(false);
				autoResized = _desc.Width != _lastLayoutWidth ||
							  _desc.Height != _lastLayoutHeight;
			}
		}
		_lastLayoutWidth = _desc.Width;
		_lastLayoutHeight = _desc.Height;
		_hasLayoutSize = true;
		_resizedThisPass = surfaceResized || autoResized;

		if (geometryDirty || _flipsActive)
		{
			_advanceFlipShifts(dt);
		}

		_updateInView();
	}

	void Surface::Tick(double dt)
	{
		mc_profileFunction();
		if (GetState() == SurfaceState::Dead)
		{
			return;
		}

		std::erase_if(
			_children,
			[this](const auto& c) -> auto
			{
				if (c->GetState() != SurfaceState::Dead)
				{
					return false;
				}

				if (_focusSurface == c.get())
				{
					_setFocusSurface(nullptr);
				}

				std::erase_if(
					_captureSurfaces,
					[c = c.get()](const auto& entry) -> bool
					{ return entry.second == c; }
				);

				Surface::AnnounceSubtreeDestroyed(c.get());

				return true;
			}
		);

		for (auto& c : _children)
		{
			if (c->GetState() != SurfaceState::Zombie)
			{
				continue;
			}

			if (_focusSurface == c.get())
			{
				_setFocusSurface(nullptr);
			}

			std::erase_if(
				_captureSurfaces,
				[c = c.get()](const auto& entry) -> bool
				{ return entry.second == c; }
			);
		}

		if (auto* modal = _topmostModalChild();
			modal != nullptr && !_focusChainContains(modal))
		{
			_setFocusSurface(modal);
		}

		if (_a11y != nullptr)
		{
			_drainA11yActions();
		}

		if (GetState() == SurfaceState::Alive && IsPlatformBacked())
		{
			auto* ctx = useContext();
			ctx->_currentSurface = this;

			InputBatch batch;
			GetPlatform()->CollectEvents(batch);
			ProcessInput(batch);

			ctx->_currentSurface = nullptr;
		}

		if (GetState() == SurfaceState::Zombie)
		{
			if (_zombieRemaining > 0)
			{
				_zombieRemaining--;
			}

			if (_zombieRemaining == 0)
			{
				_sweepChildren();
				_state = SurfaceState::Dead;
				return;
			}
		}

		_syncStates();

		{
			const Application* app = Application::main;
			std::uint64_t appSheets = app != nullptr
										  ? app->StyleSheets().Version()
										  : 0;

			if (_desc.Sheets.Version() != _sheetsVersion ||
				appSheets != _appSheetsVersion)
			{
				MarkStyleSheetsBroad();
			}
		}

		if (IsDirty() || _animating || !_dirtyComponents.empty() || _relayout ||
			_inViewDirty)
		{
			Update(dt);
		}

		if (_a11y && _a11yDirty)
		{
			if (_a11y->Active())
			{
				{
					std::scoped_lock lock(_a11yMutex);
					_a11ySnapshot = aria::Snapshot::Build(*this);
				}
				_a11yDirty = false;
			}

			_a11y->UpdateIfActive();
		}

		for (auto& i : _children)
		{
			i->Tick(dt);
		}
	}

	void Surface::Update(double dt)
	{
		auto* ctx = useContext();
		ctx->_currentSurface = this;

		bool wasAnim = _animating;
		_animating = false;

		int settle = 0;
		do
		{
			bool wasDirty = _dirty;
			_dirty = false;
			bool inViewDirty = _inViewDirty;
			_inViewDirty = false;
			std::vector<detail::NodeId> comps = std::move(_dirtyComponents);
			_dirtyComponents.clear();

			if (wasDirty)
			{
				UpdateTree(settle == 0 ? dt : 0.0);
			}
			else if (!comps.empty())
			{
				_updateDirtyComponents(comps, settle == 0 ? dt : 0.0);
			}
			else if (wasAnim || _relayout)
			{
				_advanceAnimations(dt);
				_relayout = false;
			}
			else if (inViewDirty)
			{
				_updateInView();
			}

			ctx->_store->FlushLayoutEffects(this);
		} while ((_dirty || !_dirtyComponents.empty()) && ++settle < 16);

		_sweepZombies(dt);

		if (_dirty || !_dirtyComponents.empty())
		{
			mc_error(
				ErrorCode::InvalidState,
				"layout effects re-dirtied this surface 16 times "
				"without settling (last dirty component: #{})",
				ctx->_store->LastDirty()
			);
			_dirty = false;
			_dirtyComponents.clear();
		}

		ctx->_currentSurface = nullptr;
		_repaint = true;

		MarkA11yDirty();
	}

	void Surface::Paint()
	{
		mc_profileFunction();
		if (!_root || !_repaint)
		{
			return;
		}

		_canvas.Clear();
		_repaint = false;
		_paints++;

		auto* ctx = useContext();
		Surface* previous = ctx->_currentSurface;
		ctx->_currentSurface = this;

		Rectangle viewport{
			.X = 0.0F,
			.Y = 0.0F,
			.Width = _desc.Width,
			.Height = _desc.Height,
		};

		_root->Paint(_canvas, viewport);

		for (auto& ghost : _zombies)
		{
			if (ghost == nullptr)
			{
				continue;
			}

			ghost->ResyncZombieGeometry();
			ghost->Paint(_canvas, viewport);
		}

		for (auto* c : _orderedChildren())
		{
			if (c->IsPlatformBacked())
			{
				continue;
			}

			_canvas.Save();
			_canvas.ClipRect({
				.X = c->_desc.X,
				.Y = c->_desc.Y,
				.Width = c->_desc.Width,
				.Height = c->_desc.Height,
			});
			_canvas.Translate(c->_desc.X, c->_desc.Y);
			c->Paint();
			_canvas.Append(c->_canvas);
			_canvas.Restore();
		}

		ctx->_currentSurface = previous;
	}

	void Surface::SyncTextureConsumers(gfx::TextureRegistry& registry)
	{
		_textureSeen.clear();
		for (const auto& cmd : _canvas.Commands())
		{
			if (const auto* image = std::get_if<gfx::cmds::DrawImageCmd>(&cmd))
			{
				_textureSeen.insert(image->Texture);
			}
		}

		for (auto id : _textureSeen)
		{
			if (registry.IsShared(id))
			{
				continue;
			}

			auto [it, added] = _textureAge.try_emplace(id, 0);
			if (added)
			{
				registry.Acquire(id, this);
			}
			else
			{
				it->second = 0;
			}
		}

		for (auto it = _textureAge.begin(); it != _textureAge.end();)
		{
			if (_textureSeen.contains(it->first))
			{
				++it;
				continue;
			}

			if (++it->second > TextureConsumerGrace)
			{
				registry.Release(it->first, this);
				it = _textureAge.erase(it);
			}
			else
			{
				++it;
			}
		}
	}

	static auto SubtreeContains(const detail::Node* node, detail::NodeId id)
		-> bool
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
			if (SubtreeContains(child.get(), id))
			{
				return true;
			}
		}

		return false;
	}

	auto Surface::QuerySelector(const Selector& selector) const -> NodeRef
	{
		auto* root = _root.get();
		if (root == nullptr)
		{
			return NodeRef::FromNode(nullptr);
		}

		if (root->Matches(selector))
		{
			return NodeRef::FromNode(root);
		}

		return NodeRef::FromNode(root->QuerySelector(selector));
	}

	auto Surface::QuerySelectorAll(const Selector& selector) const
		-> std::vector<NodeRef>
	{
		std::vector<NodeRef> out;
		auto* root = _root.get();
		if (root == nullptr)
		{
			return out;
		}

		if (root->Matches(selector))
		{
			out.push_back(NodeRef::FromNode(root));
		}

		for (auto* match : root->QuerySelectorAll(selector))
		{
			out.push_back(NodeRef::FromNode(match));
		}

		return out;
	}

	auto Surface::GetElementById(std::string_view elementId) const -> NodeRef
	{
		return NodeRef::FromNode(
			detail::Node::FindById(_root.get(), elementId)
		);
	}

	auto Surface::FindSurfaceContaining(detail::NodeId id) -> Surface*
	{
		if (SubtreeContains(_root.get(), id))
		{
			return this;
		}

		for (auto& c : _children)
		{
			if (auto* found = c->FindSurfaceContaining(id))
			{
				return found;
			}
		}

		return nullptr;
	}

	void Surface::ProcessInput(const InputBatch& batch)
	{
		mc_profileFunction();
		if (!_root)
		{
			return;
		}

		if (!batch.Pointer.empty() || !batch.Keyboard.empty() ||
			!batch.Text.empty())
		{
			if (auto* ctx = useContext(); ctx != nullptr)
			{
				ctx->NoteInput();
			}
		}

		for (const auto& ev : batch.Surface)
		{
			switch (ev.EventType)
			{
			case SurfaceEvent::Type::Resize:
				_desc.Width = ev.Data1;
				_desc.Height = ev.Data2;
				_relayout = true;
				if (_root != nullptr)
				{
					_root->MarkGeometryUp();
				}
				MarkA11yDirty();
				break;
			case SurfaceEvent::Type::Close:
				RequestClose();
				break;
			case SurfaceEvent::Type::DPIChange:
				MarkA11yDirty();
				if (_a11y != nullptr)
				{
					_a11y->SetScale(ev.Data1);
				}
				break;
			default:
				break;
			};

			if (_a11y == nullptr)
			{
				continue;
			}

			switch (ev.EventType)
			{
			case SurfaceEvent::Type::FocusGained:
				_a11y->SetWindowFocused(true);
				break;

			case SurfaceEvent::Type::FocusLost:
				_a11y->SetWindowFocused(false);
				break;

			case SurfaceEvent::Type::RootBoundsChanged:
				if (auto bounds = _platform->A11yRootBounds();
					bounds.has_value())
				{
					_a11y->SetRootBounds(*bounds);
				}
				break;

			default:
				break;
			}
		}

		for (size_t i = 0; i < batch.Pointer.size(); i++)
		{
			const auto& ev = batch.Pointer[i];

			// skip consecutive moves cause otherwise we get 70
			if (ev.EventType == PointerEvent::Type::Move)
			{
				if (i + 1 < batch.Pointer.size() &&
					batch.Pointer[i + 1].EventType ==
						PointerEvent::Type::Move &&
					batch.Pointer[i + 1].PointerId == ev.PointerId)
				{
					continue;
				}
			}

			RoutePointer(ev);

			if (ev.EventType == PointerEvent::Type::Up ||
				ev.EventType == PointerEvent::Type::Cancel)
			{
				ReleasePointer(ev.PointerId);
				_gestureClaims.erase(ev.PointerId);
			}
		}

		for (auto ev : batch.Pinch)
		{
			RoutePinch(ev);
		}

		for (auto ev : batch.Keyboard)
		{
			RouteKey(ev);
		}

		for (auto ev : batch.Text)
		{
			RouteText(ev);
		}

		_syncStates();
	}

	auto hoverChain(detail::Node* node) -> std::vector<detail::NodeId>
	{
		mc_profileFunction();

		std::vector<detail::NodeId> chain;
		for (auto* n = node; n != nullptr; n = n->Parent)
		{
			chain.push_back(n->Id);
		}
		return chain;
	}

	void Surface::_syncStates()
	{
		mc_profileFunction();

		constexpr auto FrameworkStates =
			detail::stateMask(ElementState::Hovered) |
			detail::stateMask(ElementState::Focused) |
			detail::stateMask(ElementState::FocusVisible) |
			detail::stateMask(ElementState::FocusWithin) |
			detail::stateMask(ElementState::Active);

		auto* root = _root.get();
		auto find = [root](detail::NodeId id) -> detail::Node*
		{
			if (root == nullptr || id == 0)
			{
				return nullptr;
			}

			return detail::Node::FindNodeById(root, id);
		};

		for (detail::NodeId id : _statefulNodes)
		{
			if (auto* node = find(id); node != nullptr)
			{
				node->States &= ~FrameworkStates;
			}
		}

		_statefulNodes.clear();

		if (root == nullptr)
		{
			return;
		}

		auto touch = [this](detail::Node* node) -> void
		{
			if (node != nullptr)
			{
				_statefulNodes.push_back(node->Id);
			}
		};

		for (auto* node = find(_hoveredNode); node != nullptr;
			 node = node->Parent)
		{
			node->SetState(ElementState::Hovered);
			touch(node);
		}

		if (auto* focused = find(_focusedNode); focused != nullptr)
		{
			focused->SetState(ElementState::Focused);
			focused->SetState(
				ElementState::FocusVisible,
				GetLastInputSource() != InputSource::Pointer
			);
			touch(focused);

			for (auto* node = focused->Parent; node != nullptr;
				 node = node->Parent)
			{
				node->SetState(ElementState::FocusWithin);
				touch(node);
			}
		}

		for (auto& [PointerId, captured] : _pointerCaptures)
		{
			(void)PointerId;
			if (auto* node = find(captured); node != nullptr)
			{
				node->SetState(ElementState::Active);
				touch(node);
			}
		}
		if (auto* node = find(_spaceActivateNode); node != nullptr)
		{
			node->SetState(ElementState::Active);
			touch(node);
		}
	}

	void Surface::UpdateHover(detail::Node* hit, const PointerEvent& ev)
	{
		mc_profileFunction();

		if (_root == nullptr)
		{
			return;
		}

		if (hit == nullptr && ev.EventType != PointerEvent::Type::Leave)
		{
			hit = detail::Node::HitTest(_root.get(), ev.X, ev.Y);
		}

		auto next = hoverChain(hit);
		auto prev = hoverChain(
			detail::Node::FindNodeById(_root.get(), _hoveredNode)
		);

		_updateCursor(hit);

		if (next == prev)
		{
			return;
		}

		auto emit = [&](detail::NodeId id, PointerEvent::Type type) -> void
		{
			auto* node = detail::Node::FindNodeById(_root.get(), id);
			if (node == nullptr || node->Events == nullptr)
			{
				return;
			}

			PointerEvent synth = ev;
			synth.EventType = type;

			node->Events->Call(
				type == PointerEvent::Type::Enter ? EventType::PointerEnter
												  : EventType::PointerLeave,
				synth
			);
		};

		for (auto id : prev)
		{
			if (std::ranges::find(next, id) == next.end())
			{
				emit(id, PointerEvent::Type::Leave);
			}
		}

		for (auto& it : std::views::reverse(next))
		{
			if (std::ranges::find(prev, it) == prev.end())
			{
				emit(it, PointerEvent::Type::Enter);
			}
		}

		_hoveredNode = hit != nullptr ? hit->Id : 0;
	}

	auto toNodeEventType(PointerEvent::Type type) -> std::optional<EventType>
	{
		switch (type)
		{
		case PointerEvent::Type::Enter:
			return EventType::PointerEnter;
		case PointerEvent::Type::Leave:
			return EventType::PointerLeave;
		case PointerEvent::Type::Down:
			return EventType::PointerDown;
		case PointerEvent::Type::Up:
			return EventType::PointerUp;
		case PointerEvent::Type::Move:
			return EventType::PointerMove;
		case PointerEvent::Type::Scroll:
			return std::nullopt;
		case PointerEvent::Type::Cancel:
			return EventType::PointerCancel;
		}
		return std::nullopt;
	}

	void Surface::RoutePointer(PointerEvent ev)
	{
		mc_profileFunction();

		if (ev.EventType == PointerEvent::Type::Down)
		{
			SetInputSource(InputSource::Pointer);
		}

		if (ev.EventType == PointerEvent::Type::Leave)
		{
			_handleLeave(ev);
			return;
		}

		bool end = ev.EventType == PointerEvent::Type::Up ||
				   ev.EventType == PointerEvent::Type::Cancel;
		auto finish = [&]() -> void
		{
			if (!end)
			{
				return;
			}
			ReleasePointer(ev.PointerId);
			ReleaseGesture(ev.PointerId, 0);
			_captureSurfaces.erase(ev.PointerId);
		};

		if (ev.EventType != PointerEvent::Type::Scroll &&
			GetCapturedNode(ev.PointerId) != 0)
		{
			auto* target = _dispatchToTree(ev);
			_handleDownFocus(target, ev);
			_updateHoverForEvent(target, ev);
			finish();
			return;
		}

		if (_tryRouteToCapture(ev) || _tryRouteToModal(ev) ||
			_tryRouteToChild(ev))
		{
			finish();
			return;
		}

		if (ev.EventType == PointerEvent::Type::Down)
		{
			if (NotifyOutsidePress(ev))
			{
				finish();
				return;
			}
			_setFocusSurface(nullptr);
		}

		if (ev.EventType == PointerEvent::Type::Scroll)
		{
			_dismissScrollLayers();
			_handleScroll(ev);
			finish();
			return;
		}

		auto* target = _dispatchToTree(ev);
		_handleDownFocus(target, ev);
		_updateHoverForEvent(target, ev);
		finish();
	}

	void Surface::_handleLeave(PointerEvent ev)
	{
		for (auto& c : _children)
		{
			if (c->GetState() == SurfaceState::Alive && !c->IsPlatformBacked())
			{
				c->RoutePointer(ev);
			}
		}

		UpdateHover(nullptr, ev);
	}

	auto Surface::_tryRouteToCapture(PointerEvent& ev) -> bool
	{
		auto it = _captureSurfaces.find(ev.PointerId);
		if (it == _captureSurfaces.end())
		{
			return false;
		}

		Surface* target = it->second;
		if (target == nullptr || target->GetState() != SurfaceState::Alive ||
			!target->IsCapturingFor(ev.PointerId))
		{
			_captureSurfaces.erase(it);
			return false;
		}

		ev.X -= target->_desc.X;
		ev.Y -= target->_desc.Y;

		target->RoutePointer(ev);

		if (!target->IsCapturingFor(ev.PointerId))
		{
			_captureSurfaces.erase(ev.PointerId);
		}

		return true;
	}

	auto Surface::_tryRouteToModal(PointerEvent& ev) -> bool
	{
		auto* modal = _topmostModalChild();
		if (modal == nullptr)
		{
			return false;
		}

		Rectangle rect{
			.X = modal->_desc.X,
			.Y = modal->_desc.Y,
			.Width = modal->_desc.Width,
			.Height = modal->_desc.Height,
		};
		if (rect.Contains({.X = ev.X, .Y = ev.Y}))
		{
			ev.X -= modal->_desc.X;
			ev.Y -= modal->_desc.Y;
			modal->RoutePointer(ev);
			if (modal->IsCapturingFor(ev.PointerId))
			{
				_captureSurfaces[ev.PointerId] = modal;
			}
		}

		if (ev.EventType == PointerEvent::Type::Down)
		{
			_setFocusSurface(modal);
		}

		return true;
	}

	auto Surface::_tryRouteToChild(PointerEvent& ev) -> bool
	{
		auto ordered = _orderedChildren();
		for (auto* c : std::views::reverse(ordered))
		{
			if (c->GetState() != SurfaceState::Alive || c->IsPlatformBacked())
			{
				continue;
			}

			Rectangle rect{
				.X = c->_desc.X,
				.Y = c->_desc.Y,
				.Width = c->_desc.Width,
				.Height = c->_desc.Height,
			};
			if (!rect.Contains({.X = ev.X, .Y = ev.Y}))
			{
				continue;
			}

			if (ev.EventType == PointerEvent::Type::Down)
			{
				NotifyOutsidePress(ev, c);
			}

			ev.X -= c->_desc.X;
			ev.Y -= c->_desc.Y;

			c->RoutePointer(ev);
			if (c->IsCapturingFor(ev.PointerId))
			{
				_captureSurfaces[ev.PointerId] = c;
			}

			if (ev.EventType == PointerEvent::Type::Down)
			{
				_setFocusSurface(c);
			}

			return true;
		}

		return false;
	}

	void Surface::_handleScroll(const PointerEvent& ev)
	{
		auto* scrollTarget = detail::Node::HitTest(
			_root.get(),
			ev.X,
			ev.Y,
			detail::HitTestFilter::Wheel
		);
		if (scrollTarget == nullptr)
		{
			return;
		}

		auto* scrollable = detail::findScrollableAncestor(scrollTarget);
		if (scrollable == nullptr)
		{
			return;
		}

		mc_profileScope("RouterPointer.Scroll");

		Vector2 target{
			.X = scrollable->ScrollOffset.X + (ev.ScrollX * mc_scrollStep),
			.Y = scrollable->ScrollOffset.Y - (ev.ScrollY * mc_scrollStep),
		};

		detail::applyScroll(scrollable, this, target, ScrollSource::Wheel);
	}

	auto Surface::_dispatchToTree(PointerEvent& ev) -> detail::Node*
	{
		return detail::dispatchPointerEvent(
			_root.get(),
			GetCapturedNode(ev.PointerId),
			ev,
			[](detail::Node* n, PointerEvent& e) -> void
			{
				if (n->Events == nullptr || e.StopPropagation)
				{
					return;
				}

				if (auto mapped = toNodeEventType(e.EventType))
				{
					n->Events->Call(*mapped, e);
				}
			}
		);
	}

	void Surface::_handleDownFocus(detail::Node* target, const PointerEvent& ev)
	{
		if (ev.EventType != PointerEvent::Type::Down || ev.PreventDefault)
		{
			return;
		}

		if (auto* focusTarget = NearestFocusable(target))
		{
			FocusNode(focusTarget->Id, FocusReason::Pointer);
		}
		else
		{
			ClearFocus(FocusReason::Pointer);
		}
	}

	void
	Surface::_updateHoverForEvent(detail::Node* target, const PointerEvent& ev)
	{
		bool updatesHover = ev.EventType == PointerEvent::Type::Move ||
							ev.EventType == PointerEvent::Type::Down ||
							ev.EventType == PointerEvent::Type::Up;
		if (!updatesHover)
		{
			return;
		}

		bool touch = ev.Device == PointerDevice::Touch;
		bool captured = GetCapturedNode(ev.PointerId) != 0 ||
						_captureSurfaces.contains(ev.PointerId);
		UpdateHover(touch || captured ? nullptr : target, ev);
	}

	void Surface::RoutePinch(PinchEvent& ev)
	{
		mc_profileFunction();

		if (_root == nullptr)
		{
			return;
		}

		auto* target = detail::Node::HitTest(_root.get(), ev.X, ev.Y);
		for (auto* node = target; node != nullptr && !ev.StopPropagation;
			 node = node->Parent)
		{
			if (node->Events != nullptr && node->Events->Has(EventType::Pinch))
			{
				node->Events->Call(events::Pinch, ev);
			}
		}
	}

	void Surface::RouteKey(KeyEvent& ev)
	{
		mc_profileFunction();

		SetInputSource(InputSource::Keyboard);

		if (ev.Code == KeyCode::Escape &&
			ev.EventType == KeyEvent::Type::Down && !ev.PreventDefault)
		{
			if (auto* dismissible = FindTopmostDismissible())
			{
				dismissible->RequestClose(SurfaceCloseReason::Escape);
				ev.PreventDefault = true;
				return;
			}
		}

		if (auto* modal = _topmostModalChild())
		{
			modal->RouteKey(ev);
			return;
		}

		if (_focusSurface != nullptr)
		{
			_focusSurface->RouteKey(ev);
			return;
		}

		detail::dispatchKeyTextEvent(
			_root.get(),
			_focusedNode,
			ev,
			[](detail::Node* n, KeyEvent& e) -> void
			{
				if (n->Events == nullptr || e.StopPropagation)
				{
					return;
				}

				EventType type = EventType::KeyDown;
				switch (e.EventType)
				{
				case KeyEvent::Type::Down:
					type = EventType::KeyDown;
					break;
				case KeyEvent::Type::Repeat:
					type = EventType::KeyRepeat;
					break;
				case KeyEvent::Type::Up:
					type = EventType::KeyUp;
					break;
				}

				n->Events->Call(type, e);
			}
		);

		if (ev.Code == KeyCode::Tab && ev.EventType != KeyEvent::Type::Up &&
			!ev.PreventDefault)
		{
			FocusNext(ev.Mods.Shift);
			return;
		}

		if (ev.Code != KeyCode::Enter && ev.Code != KeyCode::Space)
		{
			return;
		}

		if (ev.PreventDefault)
		{
			if (ev.Code == KeyCode::Space &&
				ev.EventType != KeyEvent::Type::Repeat)
			{
				_spaceActivateNode = 0;
			}
			return;
		}

		auto* target = detail::Node::FindNodeById(_root.get(), _focusedNode);
		if (target == nullptr)
		{
			return;
		}

		if (ev.Code == KeyCode::Enter)
		{
			if (ev.EventType == KeyEvent::Type::Down && IsActivatable(*target))
			{
				ActivateNode(_focusedNode, ActivationSource::Keyboard);
			}
			return;
		}

		switch (ev.EventType)
		{
		case KeyEvent::Type::Down:
			_spaceActivateNode = IsActivatable(*target) ? _focusedNode : 0;
			break;
		case KeyEvent::Type::Up:
		{
			auto id = _spaceActivateNode;
			_spaceActivateNode = 0;
			if (id != 0 && id == _focusedNode)
			{
				ActivateNode(id, ActivationSource::Keyboard);
			}
			break;
		}
		case KeyEvent::Type::Repeat:
			break;
		}
	}

	void Surface::RouteText(TextEvent& ev)
	{
		mc_profileFunction();

		SetInputSource(InputSource::Text);

		if (auto* modal = _topmostModalChild())
		{
			modal->RouteText(ev);
			return;
		}

		if (_focusSurface != nullptr)
		{
			_focusSurface->RouteText(ev);
			return;
		}

		detail::dispatchKeyTextEvent(
			_root.get(),
			_focusedNode,
			ev,
			[](detail::Node* n, TextEvent& e) -> void
			{
				if (n->Events == nullptr || e.StopPropagation)
				{
					return;
				}
				n->Events->Call(EventType::TextInput, e);
			}
		);
	}

	auto Surface::NotifyOutsidePress(
		const PointerEvent& ev,
		const Surface* inside
	) -> bool
	{
		bool consumed = false;

		auto ordered = _orderedChildren();
		for (auto* c : std::views::reverse(ordered))
		{
			if (c == inside || c->GetState() != SurfaceState::Alive)
			{
				continue;
			}

			if (c->_onOutsidePress && c->_onOutsidePress(*c, ev))
			{
				consumed = true;
			}

			if (c->NotifyOutsidePress(ev, inside))
			{
				consumed = true;
			}

			if (c->DismissOnOutsidePress() && !c->IsModal() &&
				c->GetState() == SurfaceState::Alive)
			{
				c->RequestClose(SurfaceCloseReason::OutsidePress);
				consumed = true;
			}
		}

		return consumed;
	}

	void Surface::SetInputSource(InputSource source)
	{
		if (_lastInputSource == source)
		{
			return;
		}

		bool wasVisible = _lastInputSource != InputSource::Pointer;
		bool isVisible = source != InputSource::Pointer;
		_lastInputSource = source;

		if (wasVisible != isVisible)
		{
			MarkDirty();
		}
	}

	auto toInputSource(FocusReason reason) -> InputSource
	{
		switch (reason)
		{
		case FocusReason::Pointer:
			return InputSource::Pointer;
		case FocusReason::Keyboard:
			return InputSource::Keyboard;
		case FocusReason::AssistiveTechnology:
			return InputSource::AssistiveTechnology;
		case FocusReason::Programmatic:
		default:
			return InputSource::Programmatic;
		}
	}

	void Surface::FocusNode(detail::NodeId id, FocusReason reason, bool force)
	{
		auto* target = detail::Node::FindNodeById(_root.get(), id);
		if (target == nullptr)
		{
			return;
		}

		if (!force && (target->Focus == FocusMode::None ||
					   IsPrunedForFocus(*target) || IsA11yDisabled(*target)))
		{
			return;
		}

		if (reason == FocusReason::Pointer || reason == FocusReason::Keyboard ||
			reason == FocusReason::AssistiveTechnology)
		{
			SetInputSource(toInputSource(reason));
		}

		if (_focusedNode == id)
		{
			return;
		}

		if (reason == FocusReason::Keyboard ||
			reason == FocusReason::AssistiveTechnology)
		{
			detail::scrollRectIntoView(
				target,
				this,
				detail::paintedRect(*target)
			);
		}

		auto* old = detail::Node::FindNodeById(_root.get(), _focusedNode);
		std::shared_ptr<EventView> oldEvents = old != nullptr ? old->Events
															  : nullptr;

		_focusedNode = id;
		_lastFocusReason = reason;
		_spaceActivateNode = 0;
		_syncTextInput(target);

		FireFocusEvent(oldEvents, EventType::Blur, reason);
		FireFocusEvent(target->Events, EventType::Focus, reason);

		MarkDirty();
		MarkA11yDirty();
	}

	void Surface::ClearFocus(FocusReason reason)
	{
		if (_focusedNode == 0)
		{
			return;
		}

		auto* old = detail::Node::FindNodeById(_root.get(), _focusedNode);
		std::shared_ptr<EventView> oldEvents = old != nullptr ? old->Events
															  : nullptr;

		_focusedNode = 0;
		_spaceActivateNode = 0;
		_syncTextInput(nullptr);

		if (reason == FocusReason::Pointer || reason == FocusReason::Keyboard ||
			reason == FocusReason::AssistiveTechnology)
		{
			SetInputSource(toInputSource(reason));
		}

		FireFocusEvent(oldEvents, EventType::Blur, reason);

		MarkDirty();
		MarkA11yDirty();
	}

	auto Surface::GetEffectiveFocus() const -> detail::NodeId
	{
		if (auto* modal = _topmostModalChild())
		{
			return modal->GetEffectiveFocus();
		}

		detail::NodeId focused = _focusedNode;
		const Surface* surface = _focusSurface;

		while (surface != nullptr)
		{
			if (surface->GetState() != SurfaceState::Alive)
			{
				break;
			}

			if (surface->_focusedNode != 0)
			{
				focused = surface->_focusedNode;
			}

			surface = surface->_focusSurface;
		}

		return focused;
	}

	auto Surface::BuildA11ySnapshot() const
		-> std::shared_ptr<const aria::Snapshot>
	{
		return aria::Snapshot::Build(*this);
	}

	void Surface::SetA11yBridge(std::unique_ptr<aria::Bridge> bridge)
	{
		_a11y = std::move(bridge);
		_a11yDirty = true;
	}

	auto Surface::GetA11yBridge() const -> aria::Bridge*
	{
		return _a11y.get();
	}

	void Surface::MarkA11yDirty()
	{
		_a11yDirty = true;
		if (_desc.Parent != nullptr && !IsPlatformBacked())
		{
			_desc.Parent->MarkA11yDirty();
		}
	}

	void Surface::Announce(aria::Announcement announcement)
	{
		_announcement = std::move(announcement);
		_announcementSerial++;
		MarkA11yDirty();
	}

	void Surface::ClearAnnouncement()
	{
		_announcement.reset();
		MarkA11yDirty();
	}

	auto Surface::A11ySnapshot() -> std::shared_ptr<const aria::Snapshot>
	{
		std::scoped_lock lock(_a11yMutex);
		return _a11ySnapshot;
	}

	void Surface::QueueA11yAction(aria::ActionRequest req)
	{
		std::scoped_lock lock(_a11yActionsMutex);
		_a11yActions.push_back(std::move(req));
	}

	void Surface::_drainA11yActions()
	{
		std::vector<aria::ActionRequest> actions;
		{
			std::scoped_lock lock(_a11yActionsMutex);
			actions.swap(_a11yActions);
		}

		for (const auto& action : actions)
		{
			DispatchA11yAction(action);
		}
	}

	auto Surface::ActivateNode(detail::NodeId id, ActivationSource source)
		-> bool
	{
		auto* target = detail::Node::FindNodeById(_root.get(), id);
		if (target == nullptr)
		{
			return false;
		}

		ActivateEvent ev{.Source = source};
		bool handled = false;

		for (auto* n = target; n != nullptr; n = n->Parent)
		{
			if (n->Events == nullptr || !n->Events->Has(EventType::Activate))
			{
				continue;
			}

			handled = true;
			n->Events->Call(EventType::Activate, ev);

			if (ev.StopPropagation)
			{
				break;
			}
		}

		return handled;
	}

	void Surface::FocusNodeAnywhere(
		detail::NodeId id,
		FocusReason reason,
		bool force
	)
	{
		auto* owner = FindSurfaceContaining(id);
		if (owner == nullptr)
		{
			return;
		}

		for (auto* surface = this; surface != owner;)
		{
			Surface* next = nullptr;
			for (auto& child : surface->_children)
			{
				if (child.get() == owner ||
					child->FindSurfaceContaining(id) != nullptr)
				{
					next = child.get();
					break;
				}
			}

			if (next == nullptr)
			{
				return;
			}

			surface->_setFocusSurface(next);
			surface = next;
		}

		owner->_focusSurface = nullptr;
		owner->FocusNode(id, reason, force);
	}

	void Surface::ClearFocusAnywhere(FocusReason reason)
	{
		Surface* target = this;
		for (auto* surface = _focusSurface; surface != nullptr;
			 surface = surface->_focusSurface)
		{
			if (surface->_focusedNode != 0)
			{
				target = surface;
			}
		}

		target->ClearFocus(reason);
	}

	void Surface::DispatchA11yAction(const aria::ActionRequest& request)
	{
		if (_root == nullptr)
		{
			return;
		}

		switch (request.Action)
		{
		case A11yAction::Click:
			if (auto* owner = FindSurfaceContaining(request.Target))
			{
				owner->ActivateNode(
					request.Target,
					ActivationSource::AssistiveTechnology
				);
			}
			return;

		case A11yAction::Focus:
			FocusNodeAnywhere(
				request.Target,
				FocusReason::AssistiveTechnology,
				true
			);
			return;

		case A11yAction::Blur:
			ClearFocusAnywhere(FocusReason::AssistiveTechnology);
			return;

		default:
			break;
		}

		auto* owner = FindSurfaceContaining(request.Target);
		if (owner == nullptr)
		{
			return;
		}

		auto* target =
			detail::Node::FindNodeById(owner->_root.get(), request.Target);
		if (target == nullptr)
		{
			return;
		}

		A11yActionEvent ev{
			.Action = request.Action,
			.Value = request.Value,
			.NumericValue = request.NumericValue,
		};

		for (auto* node = target; node != nullptr && !ev.StopPropagation;
			 node = node->Parent)
		{
			if (node->Events != nullptr &&
				node->Events->Has(EventType::A11yAction))
			{
				node->Events->Call(EventType::A11yAction, ev);
			}
		}
	}

	void Surface::FocusNext(bool backward)
	{
		if (_root == nullptr)
		{
			return;
		}

		std::vector<detail::Node*> all;
		CollectPreorder(_root.get(), all);

		std::vector<detail::Node*> stops;
		stops.reserve(all.size());
		for (auto* node : all)
		{
			if (IsTabStop(*node))
			{
				stops.push_back(node);
			}
		}

		if (stops.empty())
		{
			return;
		}

		auto count = static_cast<int>(stops.size());
		int current = -1;
		for (int i = 0; i < count; ++i)
		{
			if (stops[i]->Id == _focusedNode)
			{
				current = i;
				break;
			}
		}

		int start = current >= 0 ? current : (backward ? 0 : -1);

		for (int step = 1; step <= count; ++step)
		{
			int idx = backward ? (((start - step) % count) + count) % count
							   : (start + step) % count;
			if (idx != current)
			{
				FocusNode(stops[idx]->Id, FocusReason::Keyboard);
				return;
			}
		}
	}

	auto
	Surface::FocusNextWithin(detail::NodeId rootId, bool backward, bool wrap)
		-> bool
	{
		if (_root == nullptr)
		{
			return false;
		}

		auto* root = detail::Node::FindNodeById(_root.get(), rootId);
		if (root == nullptr)
		{
			return false;
		}

		std::vector<detail::Node*> all;
		CollectPreorder(root, all);

		std::vector<detail::Node*> stops;
		stops.reserve(all.size());
		for (auto* node : all)
		{
			if (IsTabStop(*node))
			{
				stops.push_back(node);
			}
		}

		if (stops.empty())
		{
			return false;
		}

		auto count = static_cast<int>(stops.size());
		int current = -1;
		for (int i = 0; i < count; ++i)
		{
			if (stops[i]->Id == _focusedNode)
			{
				current = i;
				break;
			}
		}

		int start = current >= 0 ? current : (backward ? 0 : -1);

		for (int step = 1; step <= count; ++step)
		{
			int idx;
			if (backward)
			{
				idx = start - step;
				if (idx < 0 && !wrap)
				{
					return false;
				}
				idx = ((idx % count) + count) % count;
			}
			else
			{
				idx = start + step;
				if (idx >= count && !wrap)
				{
					return false;
				}
				idx %= count;
			}

			if (idx != current)
			{
				FocusNode(stops[idx]->Id, FocusReason::Keyboard);
				return true;
			}
		}

		return false;
	}

	auto Surface::FocusEdgeWithin(detail::NodeId rootId, bool last) -> bool
	{
		if (_root == nullptr)
		{
			return false;
		}

		auto* root = detail::Node::FindNodeById(_root.get(), rootId);
		if (root == nullptr)
		{
			return false;
		}

		std::vector<detail::Node*> all;
		CollectPreorder(root, all);

		detail::Node* target = nullptr;
		for (auto* node : all)
		{
			if (IsTabStop(*node))
			{
				target = node;
				if (!last)
				{
					break;
				}
			}
		}

		if (target == nullptr)
		{
			for (auto* node : all)
			{
				if (IsFocusable(*node))
				{
					target = node;
					if (!last)
					{
						break;
					}
				}
			}
		}

		if (target == nullptr)
		{
			return false;
		}

		FocusNode(target->Id, FocusReason::Keyboard);
		return true;
	}

	void Surface::CapturePointer(detail::NodeId id, std::uint32_t pointerId)
	{
		if (id == 0)
		{
			_pointerCaptures.erase(pointerId);
			return;
		}
		_pointerCaptures[pointerId] = id;
	}

	auto Surface::TryCapturePointer(detail::NodeId id, std::uint32_t pointerId)
		-> bool
	{
		if (id == 0)
		{
			_pointerCaptures.erase(pointerId);
			return true;
		}
		auto it = _pointerCaptures.find(pointerId);
		if (it != _pointerCaptures.end() && it->second != 0 && it->second != id)
		{
			return false;
		}
		_pointerCaptures[pointerId] = id;
		return true;
	}

	void Surface::ReleasePointer(std::uint32_t pointerId)
	{
		_pointerCaptures.erase(pointerId);
		_captureSurfaces.erase(pointerId);
	}

	auto Surface::IsCapturingFor(std::uint32_t pointerId) const -> bool
	{
		if (_pointerCaptures.contains(pointerId))
		{
			return true;
		}
		auto it = _captureSurfaces.find(pointerId);
		if (it == _captureSurfaces.end() || it->second == nullptr)
		{
			return false;
		}
		return it->second->GetState() == SurfaceState::Alive &&
			   it->second->IsCapturingFor(pointerId);
	}

	auto Surface::GetCapturedNode(std::uint32_t pointerId) const
		-> detail::NodeId
	{
		auto it = _pointerCaptures.find(pointerId);
		return it != _pointerCaptures.end() ? it->second : 0;
	}

	auto Surface::ClaimGesture(std::uint32_t pointerId, std::uint64_t owner)
		-> bool
	{
		auto it = _gestureClaims.find(pointerId);
		if (it == _gestureClaims.end())
		{
			_gestureClaims[pointerId] = owner;
			return true;
		}
		return it->second == owner;
	}

	void Surface::ReleaseGesture(std::uint32_t pointerId, std::uint64_t owner)
	{
		auto it = _gestureClaims.find(pointerId);
		if (it != _gestureClaims.end() && (owner == 0 || it->second == owner))
		{
			_gestureClaims.erase(it);
		}
	}

	auto Surface::GestureOwner(std::uint32_t pointerId) const -> std::uint64_t
	{
		auto it = _gestureClaims.find(pointerId);
		return it != _gestureClaims.end() ? it->second : 0;
	}

	namespace
	{
		auto LocalClipboard() -> std::string&
		{
			static std::string text;
			return text;
		}
	}

	auto Surface::GetClipboardText() -> std::string
	{
		auto* platform = Application::main != nullptr
							 ? Application::main->Platform()
							 : nullptr;
		if (platform == nullptr)
		{
			return LocalClipboard();
		}

		return platform->Clipboard()->GetText();
	}

	void Surface::SetClipboardText(std::string_view text)
	{
		auto* platform = Application::main != nullptr
							 ? Application::main->Platform()
							 : nullptr;
		if (platform == nullptr)
		{
			LocalClipboard() = std::string(text);
			return;
		}

		platform->Clipboard()->SetText(text);
	}

	void Surface::SetImeCursorRect(Rectangle rect)
	{
		if (_platform != nullptr)
		{
			_platform->SetImeCursorRect(rect);
		}
	}

	void Surface::_syncTextInput(detail::Node* node)
	{
		bool want = node != nullptr &&
					((node->A11y != nullptr &&
					  aria::isTextInputRole(node->A11y->Role)) ||
					 (node->Events != nullptr &&
					  node->Events->Has(EventType::TextInput)));
		if (want == _textInputFocused)
		{
			return;
		}

		_textInputFocused = want;
		if (_platform != nullptr)
		{
			_platform->SetTextInputEnabled(want);
		}
	}

	void Surface::_updateCursor(detail::Node* node)
	{
		auto shape = NearestCursor(node);
		if (shape == _cursor)
		{
			return;
		}

		_cursor = shape;
		if (_platform != nullptr)
		{
			_platform->SetCursor(shape);
		}
	}

	void Surface::Print(int depth) const
	{
		std::string indent(static_cast<size_t>(depth * 2), ' ');

		mc_info(
			"{}[Surface w={} h={} x={} y={}{}]",
			indent,
			GetDescriptor().Width,
			GetDescriptor().Height,
			GetDescriptor().X,
			GetDescriptor().Y,
			_platform == nullptr ? " (composite)" : ""
		);
		if (_root)
		{
			_root->Print(depth + 1);
		}

		for (const auto& c : _children)
		{
			c->Print(depth + 1);
		}
	}

	void Surface::RequestClose()
	{
		RequestClose(SurfaceCloseReason::Programmatic);
	}

	void Surface::RequestClose(SurfaceCloseReason reason)
	{
		if (_state != SurfaceState::Alive)
		{
			return;
		}

		_closeReason = reason;

		if (_onClose && !_onClose(*this, reason))
		{

			return;
		}

		if (Application::main != nullptr && !Application::main->EmitEvent(
												ApplicationEvent::SurfaceClosed,
												this
											))
		{
			return;
		}

		_state = SurfaceState::Zombie;
		_zombieRemaining = _zombieTimeout;

		for (auto& c : _children)
		{
			c->RequestClose(reason);
		}
	}

	auto Surface::DetachChild(Surface* which) -> std::unique_ptr<Surface>
	{
		std::unique_ptr<Surface> ptr = nullptr;

		std::erase_if(
			_children,
			[&ptr, which](auto& surface) -> auto
			{
				if (surface.get() == which)
				{
					ptr = std::move(surface);
					return true;
				}

				return false;
			}
		);

		return ptr;
	}

	void Surface::AnnounceSubtreeDestroyed(Surface* s)
	{
		if (Application::main == nullptr)
		{
			return;
		}

		for (auto& c : s->_children)
		{
			AnnounceSubtreeDestroyed(c.get());
		}
		Application::main->EmitEvent(ApplicationEvent::SurfaceDestroyed, s);
	}

	void Surface::_sweepChildren()
	{
		for (auto& c : _children)
		{
			if (c->GetState() == SurfaceState::Alive)
			{
				bool cancelled = !Application::main->EmitEvent(
					ApplicationEvent::SurfaceClosed,
					c.get()
				);
				if (cancelled)
				{
					Surface* target = nullptr;
					for (auto* p = this->_desc.Parent; p != nullptr;
						 p = p->_desc.Parent)
					{
						if (p->GetState() == SurfaceState::Alive)
						{
							target = p;
							break;
						}
					}
					Application::main->_pendingReparents
						.emplace_back(this, c.get(), target);
				}
				else
				{
					c->_state = SurfaceState::Zombie;
					c->_zombieRemaining = c->_zombieTimeout;

					for (auto& gc : c->_children)
					{
						gc->RequestClose();
					}
				}
			}
			else if (c->GetState() == SurfaceState::Zombie)
			{
				c->_sweepChildren();
			}
		}
	}

	void Surface::RegisterZombieRoot(std::unique_ptr<detail::Node> root)
	{
		if (root == nullptr)
		{
			return;
		}

		_zombies.push_back(std::move(root));
		MarkA11yDirty();

		if (HasZombieRules() && _zombies.back() != nullptr)
		{
			_resolveGhostDeclared(*_zombies.back());
		}
	}

	void Surface::RegisterGhostHost(detail::Node* parent)
	{
		if (parent == nullptr)
		{
			return;
		}

		if (std::ranges::find(_ghostHosts, parent->Id) != _ghostHosts.end())
		{
			return;
		}

		_ghostHosts.push_back(parent->Id);

		if (HasZombieRules())
		{
			for (auto& ghost : parent->Ghosts->Children)
			{
				if (ghost != nullptr)
				{
					_resolveGhostDeclared(*ghost);
				}
			}
		}
	}

	auto isExitDeclaration(styles::StyleProperty prop) -> bool
	{
		switch (prop)
		{
#define mc_animatable(name)                                                    \
	case styles::StyleProperty::name:                                          \
		return true;
		mc_animatableProperties
#undef mc_animatable
			case styles::StyleProperty::Transition:
			return true;
			default : return false;
		}
	}

	void Surface::_refreshZombieRules()
	{
		const Application* app = Application::main;
		std::uint64_t appVersion = app != nullptr ? app->StyleSheets().Version()
												  : 0;
		std::uint64_t version = _desc.Sheets.Version();

		if (version == _zombieRulesVersion &&
			appVersion == _zombieRulesAppVersion)
		{
			return;
		}

		_zombieRulesVersion = version;
		_zombieRulesAppVersion = appVersion;
		_zombieRules.clear();

		auto collect = [this](const styles::StyleSheetList& list) -> void
		{
			for (const auto& entry : list.Entries())
			{
				for (const auto& rule : entry.Sheet.Rules())
				{
					if (rule.Selector.Empty() || !rule.Selector.Part().empty())
					{
						continue;
					}

					constexpr auto ZombieBit = detail::stateMask(
						ElementState::Zombie
					);
					if ((rule.Selector.StateBits() & ZombieBit) != ZombieBit)
					{
						continue;
					}

					bool exits = std::ranges::any_of(
						rule.Declarations.Entries(),
						[](const styles::StyleEntry& e) -> bool
						{ return isExitDeclaration(e.Prop); }
					);
					if (!exits)
					{
						continue;
					}

					_zombieRules.push_back(rule.Selector);
				}
			}
		};

		if (app != nullptr)
		{
			collect(app->StyleSheets());
		}
		collect(_desc.Sheets);
	}

	auto Surface::ZombieRuleMatches(const detail::Node& node) const -> bool
	{
		return std::ranges::any_of(
			_zombieRules,
			[&node](const Selector& selector) -> bool
			{ return selector.Matches(node); }
		);
	}

	void Surface::ReleaseSubtreeInteraction(const detail::Node& subtree)
	{
		auto findIn = [](const detail::Node& root,
						 detail::NodeId id) -> detail::Node*
		{
			if (id == 0)
			{
				return nullptr;
			}

			std::vector<const detail::Node*> stack{&root};
			while (!stack.empty())
			{
				const detail::Node* node = stack.back();
				stack.pop_back();

				if (node->Id == id)
				{
					return const_cast<detail::Node*>(node);
				}

				for (const auto& child : node->Children)
				{
					if (child != nullptr)
					{
						stack.push_back(child.get());
					}
				}
			}

			return nullptr;
		};

		if (auto* focused = findIn(subtree, _focusedNode); focused != nullptr)
		{
			auto events = focused->Events;
			_focusedNode = 0;
			_spaceActivateNode = 0;
			FireFocusEvent(events, EventType::Blur, FocusReason::Programmatic);
			MarkA11yDirty();
		}

		for (auto it = _pointerCaptures.begin(); it != _pointerCaptures.end();)
		{
			if (findIn(subtree, it->second) != nullptr)
			{
				it = _pointerCaptures.erase(it);
			}
			else
			{
				++it;
			}
		}

		if (findIn(subtree, _hoveredNode) != nullptr)
		{
			_hoveredNode = 0;
			_updateCursor(nullptr);
		}

		if (findIn(subtree, _spaceActivateNode) != nullptr)
		{
			_spaceActivateNode = 0;
		}
	}

	auto Surface::ZombieCount() const -> std::size_t
	{
		std::size_t count = _zombies.size();

		auto walk = [&count](auto&& self, const detail::Node& node) -> void
		{
			if (node.Ghosts == nullptr)
			{
				return;
			}

			count += node.Ghosts->Children.size();
			for (const auto& ghost : node.Ghosts->Children)
			{
				if (ghost != nullptr)
				{
					self(self, *ghost);
				}
			}
		};

		if (_root != nullptr)
		{
			walk(walk, *_root);
		}

		for (const auto& ghost : _zombies)
		{
			if (ghost != nullptr)
			{
				walk(walk, *ghost);
			}
		}

		return count;
	}

	void Surface::_resolveGhostDeclared(detail::Node& node)
	{
		styles::StyleList declared = node.InlineStyle;
		styles::SheetScope::ResolveInto(declared, node);

		if (const Application* app = Application::main; app != nullptr)
		{
			app->StyleSheets().ResolveInto(declared, node);
		}
		_desc.Sheets.ResolveInto(declared, node);

		if (node.Declared.Assign(declared))
		{
			node.StyleDirty = true;
			node.MarkStyleUp();
			node.DepGroups = node.Declared.DependentGroups();
		}

		for (auto& child : node.Children)
		{
			if (child != nullptr)
			{
				_resolveGhostDeclared(*child);
			}
		}
	}

	void Surface::_sweepZombies(double dt)
	{
		if (_zombies.empty() && _ghostHosts.empty())
		{
			return;
		}

		auto* ctx = useContext();
		double nowMs = ctx->TimeMs();
		bool freed = false;

		const auto& baseStyle = _root != nullptr
									? _root->ResolveStyle()
									: styles::detail::styleStore().Resolve(
										  styles::DefaultStyleId
									  );

		for (auto id : _ghostHosts)
		{
			if (auto* host = ctx->FindNodeById(id); host != nullptr)
			{
				host->TickGhost(nowMs, dt, host->ResolveStyle());
			}
		}

		std::erase_if(
			_ghostHosts,
			[ctx](detail::NodeId id) -> bool
			{
				auto* host = ctx->FindNodeById(id);
				return host == nullptr || host->Ghosts == nullptr ||
					   host->Ghosts->Children.empty();
			}
		);

		std::erase_if(
			_zombies,
			[ctx, nowMs, dt, &baseStyle, &freed](
				std::unique_ptr<detail::Node>& root
			) -> bool
			{
				if (root == nullptr)
				{
					return true;
				}

				if (!root->TickGhost(nowMs, dt, baseStyle))
				{
					return false;
				}

				(void)ctx;
				root->KillZombie();
				freed = true;
				return true;
			}
		);

		if (freed)
		{
			MarkA11yDirty();
			RequestRepaint();
		}

		if (!_zombies.empty() || !_ghostHosts.empty())
		{
			if (ctx->_store->ActiveAnimationCount() > 0)
			{
				MarkAnimating();
			}
		}
	}

	auto useSurface() -> Surface*
	{
		return useContext()->CurrentSurface();
	}
}
