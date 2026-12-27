#pragma once
#include "gfx/Canvas.h"
#include "core/Node.h"
#include "core/NodeRef.h"
#include "style/StyleSheet.h"
#include "style/UnitContext.h"
#include "utils/ThreadGuard.h"
#include "a11y/Snapshot.h"
#include "gfx/RenderDevice.h"
#include "gfx/RenderTarget.h"
#include "gfx/Texture.h"
#include "input/InputTypes.h"
#include "platform/PlatformSurface.h"
#include <algorithm>
#include <memory>
#include <mutex>
#include <optional>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace mocca
{
	class Surface;

	namespace gfx
	{
		class TextureRegistry;
	}

	namespace aria
	{
		class SnapshotBuilder;
	}

	namespace SurfaceFlags
	{
		using FlagType = uint64_t;

		constexpr FlagType None = 0;
		constexpr FlagType External = 1 << 0;
		constexpr FlagType AutomaticSize = 1 << 1;
		constexpr FlagType Modal = 1 << 2;
		constexpr FlagType Dismissible = 1 << 3;
		constexpr FlagType DismissOnEscape = 1 << 4;
		constexpr FlagType DismissOnOutsidePress = 1 << 5;
		constexpr FlagType DismissOnScroll = 1 << 6;
		constexpr FlagType NoResize =
			1 << 7; // for external windows, pretty obvious
	};

	enum class SurfaceState : char
	{
		Alive,
		Zombie,
		Dead,
	};

	enum class SurfaceCloseReason : char
	{
		Programmatic,
		Escape,
		OutsidePress,
		Scroll,
	};

	struct SurfaceDesc
	{
		struct ContextAnchor
		{
			// equal to desc.Parent unless a reparent takes place (duh)
			Surface* Parent = nullptr;
			detail::NodeId Anchor = 0;
		};

		float Width;
		float Height;
		float X = -1;
		float Y = -1;
		std::string Title;
		std::string Id;
		uint64_t Flags = SurfaceFlags::None;
		int Layer = 0;
		Surface* Parent = nullptr;
		ContextAnchor Context;
		ComponentFn Root;

		styles::StyleSheetList Sheets;
	};

	class Surface : public aria::Provider
	{
	public:
		Surface(const SurfaceDesc& desc)
		{
			_desc = desc;
			_zOrder = AllocateZOrder();
		}

		~Surface() override;

		void UpdateTree(double dt);
		void Update(double dt);
		void Tick(double dt);
		void Paint();
		void SyncTextureConsumers(gfx::TextureRegistry& registry);
		void Print(int depth = 0) const;

		void RegisterZombieRoot(std::unique_ptr<detail::Node> root);
		void RegisterGhostHost(detail::Node* parent);

		[[nodiscard]] auto HasZombieRules() const -> bool
		{
			return !_zombieRules.empty();
		}
		[[nodiscard]] auto ZombieRuleMatches(const detail::Node& node) const
			-> bool;

		void ReleaseSubtreeInteraction(const detail::Node& subtree);

		void SetZombieExitsEnabled(bool on)
		{
			_zombieExitsEnabled = on;
		}
		[[nodiscard]] auto ZombieExitsEnabled() const -> bool
		{
			return _zombieExitsEnabled;
		}

		void SetZombieExitTimeoutMs(double ms)
		{
			_zombieExitTimeoutMs = ms;
		}
		[[nodiscard]] auto ZombieExitTimeoutMs() const -> double
		{
			return _zombieExitTimeoutMs;
		}

		[[nodiscard]] auto PaintCount() const -> std::uint64_t
		{
			return _paints;
		}
		[[nodiscard]] auto ZombieCount() const -> std::size_t;

		void MarkDirty()
		{
			mc_assertUiThread("Surface::MarkDirty");
			_dirty = true;
			if (_desc.Parent != nullptr && !IsPlatformBacked())
			{
				_desc.Parent->MarkDirty();
			}
		}

		void MarkComponentDirty(detail::NodeId id)
		{
			mc_assertUiThread("Surface::MarkComponentDirty");
			if (std::find(
					_dirtyComponents.begin(),
					_dirtyComponents.end(),
					id
				) == _dirtyComponents.end())
			{
				_dirtyComponents.push_back(id);
			}
		}

		void MarkRootComponentDirty()
		{
			MarkComponentDirty(_rootComponentId);
		}

		[[nodiscard]] auto IsRootComponent(detail::NodeId id) const -> bool
		{
			return _rootComponentId != 0 && id == _rootComponentId;
		}

		[[nodiscard]] auto RootComponentId() const -> detail::NodeId
		{
			return _rootComponentId;
		}

		void MarkAnimating()
		{
			_animating = true;
		}

		void MarkLayoutAnimating()
		{
			_layoutAnimating = true;
		}

		[[nodiscard]] auto IsLayoutAnimating() const -> bool
		{
			return _layoutAnimating;
		}

		[[nodiscard]] auto IsAnimating() const -> bool
		{
			if (_animating)
			{
				return true;
			}

			for (const auto& child : _children)
			{
				if (child->IsAnimating())
				{
					return true;
				}
			}

			return false;
		}

		void RequestRepaint()
		{
			mc_assertUiThread("Surface::RequestRepaint");
			_repaint = true;
			if (_desc.Parent != nullptr && !IsPlatformBacked())
			{
				_desc.Parent->RequestRepaint();
			}
		}

		auto DetachChild(Surface* which) -> std::unique_ptr<Surface>;

		[[nodiscard]] auto GetDrawData() const
			-> std::span<const gfx::cmds::DrawCommand>
		{
			return _canvas.Commands();
		}

		[[nodiscard]] auto GetDescriptor() const -> SurfaceDesc
		{
			return _desc;
		}

		[[nodiscard]] auto ViewportSize() const -> Vector2
		{
			return {.X = _desc.Width, .Y = _desc.Height};
		}

		[[nodiscard]] auto GetId() const -> std::string_view
		{
			return _desc.Id;
		}

		[[nodiscard]] auto GetContextAnchor() const
			-> const SurfaceDesc::ContextAnchor&
		{
			return _desc.Context;
		}

		[[nodiscard]] auto GetPlatform() const -> PlatformSurface*
		{
			return _platform.get();
		}

		[[nodiscard]] auto IsPlatformBacked() const -> bool
		{
			return _platform != nullptr;
		}

		[[nodiscard]] auto IsExternal() const -> bool
		{
			return (static_cast<int>(_desc.Flags) &
					static_cast<int>(SurfaceFlags::External)) != 0;
		}

		[[nodiscard]] auto IsAutomaticSize() const -> bool
		{
			return (static_cast<int>(_desc.Flags) &
					static_cast<int>(SurfaceFlags::AutomaticSize)) != 0;
		}

		[[nodiscard]] auto IsModal() const -> bool
		{
			return (static_cast<int>(_desc.Flags) &
					static_cast<int>(SurfaceFlags::Modal)) != 0;
		}

		[[nodiscard]] auto IsDismissible() const -> bool
		{
			return (static_cast<int>(_desc.Flags) &
					static_cast<int>(SurfaceFlags::Dismissible)) != 0;
		}

		[[nodiscard]] auto DismissOnEscape() const -> bool
		{
			return _dismissFlag(SurfaceFlags::DismissOnEscape, IsDismissible());
		}

		[[nodiscard]] auto DismissOnOutsidePress() const -> bool
		{
			return _dismissFlag(
				SurfaceFlags::DismissOnOutsidePress,
				IsDismissible()
			);
		}

		[[nodiscard]] auto DismissOnScroll() const -> bool
		{
			return _dismissFlag(SurfaceFlags::DismissOnScroll, IsDismissible());
		}

		void SetFrame(Rectangle frame);
		[[nodiscard]] auto GetFrame() const -> Rectangle
		{
			return {
				.X = _desc.X,
				.Y = _desc.Y,
				.Width = _desc.Width,
				.Height = _desc.Height,
			};
		}

		[[nodiscard]] auto GetLayer() const -> int
		{
			return _desc.Layer;
		}

		[[nodiscard]] auto GetZOrder() const -> uint64_t
		{
			return _zOrder;
		}

		// for external windows this does nothing, think it's obvious
		void SetLayer(int layer);
		void Raise();
		void Lower();
		void BringToFront();

		[[nodiscard]] auto GetTopmostChild() const -> Surface*;
		auto FindTopmostDismissible() -> Surface*;

		[[nodiscard]] auto GetState() const -> SurfaceState
		{
			return _state;
		}

		[[nodiscard]] auto GetParent() const -> Surface*
		{
			return _desc.Parent;
		}

		void RequestClose();
		void RequestClose(SurfaceCloseReason reason);
		[[nodiscard]] auto GetCloseReason() const -> SurfaceCloseReason
		{
			return _closeReason;
		}

		void OnClose(std::function<bool(Surface&, SurfaceCloseReason)> cb)
		{
			_onClose = std::move(cb);
		}
		void ForceDestroy()
		{
			_state = SurfaceState::Dead;
		}

		// gets to live indefinitely until a ReleaseClose is issued
		static constexpr int ZombieHold = -1;

		void SetZombieTimeout(int frames)
		{
			_zombieTimeout = frames;
			if (_state == SurfaceState::Zombie)
			{
				_zombieRemaining = _zombieTimeout;
			}
		}

		void ReleaseClose()
		{
			if (_state == SurfaceState::Zombie)
			{
				_zombieRemaining = 0;
			}
		}

		void Revive()
		{
			if (_state != SurfaceState::Zombie)
			{
				return;
			}

			_state = SurfaceState::Alive;
			_zombieRemaining = 0;
			_zombieTimeout = 0;
			MarkDirty();
			RequestRepaint();
		}

		[[nodiscard]] auto IsDirty() const -> bool
		{
			return _dirty;
		}

		[[nodiscard]] auto Tree() const -> detail::Node*
		{
			return _root.get();
		}

		[[nodiscard]] auto QuerySelector(const Selector& selector) const
			-> NodeRef;
		[[nodiscard]] auto QuerySelectorAll(const Selector& selector) const
			-> std::vector<NodeRef>;
		[[nodiscard]] auto GetElementById(std::string_view elementId) const
			-> NodeRef;

		auto StyleSheets() -> styles::StyleSheetList&
		{
			return _desc.Sheets;
		}

		[[nodiscard]] auto StyleSheets() const -> const styles::StyleSheetList&
		{
			return _desc.Sheets;
		}

		void MarkStyleSheetsDirty(detail::NodeId node)
		{
			_styleDirtyNodes.push_back(node);
			_relayout = true;
		}

		void MarkStyleSheetsStale(detail::NodeId node)
		{
			_styleDirtyNodes.push_back(node);
		}

		void MarkStyleSheetsBroad()
		{
			_sheetsFullDirty = true;
			_relayout = true;
		}

		void SetNodeUnitDeps(detail::NodeId id, std::uint8_t deps);

		void TrackInView(detail::Node* node);
		void MarkInViewDirty();

		[[nodiscard]] auto FindSurfaceContaining(detail::NodeId id) -> Surface*;

		void SetA11yBridge(std::unique_ptr<aria::Bridge> bridge);
		[[nodiscard]] auto GetA11yBridge() const -> aria::Bridge*;

		void MarkA11yDirty();
		[[nodiscard]] auto IsA11yDirty() const -> bool
		{
			return _a11yDirty;
		}

		void Announce(aria::Announcement announcement);
		void ClearAnnouncement();
		[[nodiscard]] auto GetAnnouncement() const
			-> const std::optional<aria::Announcement>&
		{
			return _announcement;
		}
		[[nodiscard]] auto GetAnnouncementSerial() const -> uint64_t
		{
			return _announcementSerial;
		}

		[[nodiscard]] auto A11ySnapshot()
			-> std::shared_ptr<const aria::Snapshot> override;
		void QueueA11yAction(aria::ActionRequest req) override;

		[[nodiscard]] auto BuildA11ySnapshot() const
			-> std::shared_ptr<const aria::Snapshot>;

		void ProcessInput(const InputBatch& batch);

		void FocusNode(
			detail::NodeId id,
			FocusReason reason = FocusReason::Programmatic,
			bool force = false
		);
		void ClearFocus(FocusReason reason = FocusReason::Programmatic);
		void FocusNext(bool backward = false);
		auto
		FocusNextWithin(detail::NodeId root, bool backward, bool wrap = true)
			-> bool;
		auto FocusEdgeWithin(detail::NodeId root, bool last) -> bool;
		[[nodiscard]] auto GetFocusedNode() const -> detail::NodeId
		{
			return _focusedNode;
		}

		[[nodiscard]] auto GetLastFocusReason() const -> FocusReason
		{
			return _lastFocusReason;
		}

		[[nodiscard]] auto GetLastInputSource() const -> InputSource
		{
			return _lastInputSource;
		}

		void SetInputSource(InputSource source);

		[[nodiscard]] auto GetEffectiveFocus() const -> detail::NodeId;

		auto ActivateNode(
			detail::NodeId id,
			ActivationSource source = ActivationSource::Programmatic
		) -> bool;

		void FocusNodeAnywhere(
			detail::NodeId id,
			FocusReason reason = FocusReason::Programmatic,
			bool force = false
		);
		void ClearFocusAnywhere(FocusReason reason = FocusReason::Programmatic);
		void DispatchA11yAction(const aria::ActionRequest& request);

		void CapturePointer(detail::NodeId id, std::uint32_t pointerId = 0);
		auto TryCapturePointer(detail::NodeId id, std::uint32_t pointerId = 0)
			-> bool;
		void ReleasePointer(std::uint32_t pointerId = 0);
		[[nodiscard]] auto GetCapturedNode(std::uint32_t pointerId = 0) const
			-> detail::NodeId;

		auto ClaimGesture(std::uint32_t pointerId, std::uint64_t owner) -> bool;
		void ReleaseGesture(std::uint32_t pointerId, std::uint64_t owner);
		[[nodiscard]] auto GestureOwner(std::uint32_t pointerId) const
			-> std::uint64_t;

		static auto GetClipboardText() -> std::string;
		static void SetClipboardText(std::string_view text);
		void SetImeCursorRect(Rectangle rect);

		[[nodiscard]] auto GetPrimaryModifier() const -> PrimaryModifier
		{
			return _platform != nullptr ? _platform->PrimaryModifier()
										: PrimaryModifier::Ctrl;
		}

		[[nodiscard]] auto IsTextInputFocused() const -> bool
		{
			return _textInputFocused;
		}

		[[nodiscard]] auto IsCapturing() const -> bool
		{
			return !_pointerCaptures.empty() || !_captureSurfaces.empty();
		}
		[[nodiscard]] auto IsCapturingFor(std::uint32_t pointerId) const
			-> bool;

		void OnOutsidePress(
			const std::function<bool(Surface&, const PointerEvent&)>& cb
		)
		{
			_onOutsidePress = cb;
		}

		void RouteKey(KeyEvent& ev);
		void RouteText(TextEvent& ev);
		void RoutePinch(PinchEvent& ev);

	protected:
		void RoutePointer(PointerEvent ev);
		void UpdateHover(detail::Node* hit, const PointerEvent& ev);
		auto NotifyOutsidePress(
			const PointerEvent& ev,
			const Surface* inside = nullptr
		) -> bool;

	private:
		static auto AllocateZOrder() -> uint64_t;
		[[nodiscard]] auto
		_dismissFlag(SurfaceFlags::FlagType flag, bool fallback) const -> bool;
		[[nodiscard]] auto _orderedChildren() const -> std::vector<Surface*>;
		void _dismissScrollLayers();
		[[nodiscard]] auto _topmostModalChild() const -> Surface*;
		[[nodiscard]] auto _focusChainContains(const Surface* surface) const
			-> bool;
		void _setFocusSurface(Surface* surface);
		void _sweepChildren();
		void _sweepZombies(double dt);
		void _refreshZombieRules();
		void _resolveGhostDeclared(detail::Node& node);
		void _updateDirtyComponents(
			const std::vector<detail::NodeId>& components,
			double dt
		);
		void _updateCursor(detail::Node* node);
		void _syncStates();
		void _applyStyleSheets();
		void _syncStyleSheets();
		void _invalidateUnitNodes(
			std::unordered_set<detail::NodeId>& nodes,
			std::uint8_t mask
		);
		void _trackRootBasis();
		void _updateInView();
		void _advanceAnimations(double dt);
		[[nodiscard]] auto _inheritedStyle() const
			-> const styles::ComputedStyle*;
		void _ensureRootYogaNode();
		void _layoutTree(bool surfaceResized);
		void _advanceFlipShifts(double dt);
		void _preflightText();
		void _drainA11yActions();
		void _handleLeave(PointerEvent ev);
		auto _tryRouteToCapture(PointerEvent& ev) -> bool;
		auto _tryRouteToModal(PointerEvent& ev) -> bool;
		auto _tryRouteToChild(PointerEvent& ev) -> bool;
		void _handleScroll(const PointerEvent& ev);
		auto _dispatchToTree(PointerEvent& ev) -> detail::Node*;
		void _handleDownFocus(detail::Node* target, const PointerEvent& ev);
		void _updateHoverForEvent(detail::Node* target, const PointerEvent& ev);
		[[nodiscard]] auto _findSurfaceWithRootComponent(detail::NodeId id)
			-> Surface*;

		void _syncTextInput(detail::Node* node);
		static void AnnounceSubtreeDestroyed(Surface* s);

		SurfaceDesc _desc;
		std::unique_ptr<PlatformSurface> _platform;
		detail::NodeId _rootId = 0;
		detail::NodeId _rootComponentId = 0;
		std::unique_ptr<detail::Node> _root = nullptr;
		std::vector<std::unique_ptr<detail::Node>> _zombies;
		std::vector<detail::NodeId> _ghostHosts;
		std::vector<Selector> _zombieRules;
		double _zombieExitTimeoutMs = 2000.0;
		bool _zombieExitsEnabled = true;
		std::uint64_t _zombieRulesVersion = ~0ULL;
		std::uint64_t _zombieRulesAppVersion = ~0ULL;
		std::uint64_t _paints = 0;
		bool _textInputFocused = false;
		SurfaceState _state = SurfaceState::Alive;
		uint64_t _zOrder = 0;
		std::vector<detail::NodeId> _dirtyComponents;
		bool _dirty = true;
		bool _animating = false;
		bool _layoutAnimating = false;
		bool _resizedThisPass = false;
		bool _flipsActive = false;
		bool _hasLayoutSize = false;
		float _lastLayoutWidth = 0.0F;
		float _lastLayoutHeight = 0.0F;
		float _viewportWidth = -1.0F;
		float _viewportHeight = -1.0F;
		float _rootFontSize = styles::RootFontSize;
		float _rootLineHeight = 0.0F;
		styles::detail::FontMetrics _rootFont{};
		std::unordered_set<detail::NodeId> _viewportNodes;
		std::unordered_set<detail::NodeId> _rootNodes;
		bool _repaint = true;
		bool _relayout = false;
		bool _preflightWholeTree = false;
		bool _sheetsFullDirty = true;
		bool _inViewDirty = false;
		std::vector<detail::NodeId> _inViewNodes;
		std::vector<detail::NodeId> _styleDirtyNodes;
		std::uint64_t _appSheetsVersion = 0;
		std::uint64_t _sheetsVersion = 0;
		std::vector<detail::NodeId> _preflightRoots;
		CursorShapeType _cursor = CursorShapeType::Default;

		int _zombieTimeout = 0;
		int _zombieRemaining = 0;
		gfx::Canvas _canvas;

		std::unordered_map<gfx::TextureId, int, gfx::TextureIdHash> _textureAge;
		std::unordered_set<gfx::TextureId, gfx::TextureIdHash> _textureSeen;

		std::vector<std::unique_ptr<Surface>> _children;

		detail::NodeId _focusedNode = 0;
		detail::NodeId _savedFocusedNode = 0;
		FocusReason _lastFocusReason = FocusReason::Programmatic;
		InputSource _lastInputSource = InputSource::Programmatic;
		detail::NodeId _spaceActivateNode = 0;
		std::unordered_map<std::uint32_t, detail::NodeId> _pointerCaptures;
		std::unordered_map<std::uint32_t, std::uint64_t> _gestureClaims;
		detail::NodeId _hoveredNode = 0;
		std::vector<detail::NodeId> _statefulNodes;

		std::function<bool(Surface&, const PointerEvent&)> _onOutsidePress;
		std::function<bool(Surface&, SurfaceCloseReason)> _onClose;
		SurfaceCloseReason _closeReason = SurfaceCloseReason::Programmatic;

		Surface* _focusSurface = nullptr;
		std::unordered_map<std::uint32_t, Surface*> _captureSurfaces;

		std::unique_ptr<gfx::RenderTarget> _target;

		std::unique_ptr<aria::Bridge> _a11y;
		mutable std::mutex _a11yMutex;
		std::shared_ptr<const aria::Snapshot> _a11ySnapshot;
		bool _a11yDirty = true;
		std::vector<aria::ActionRequest> _a11yActions;
		std::mutex _a11yActionsMutex;
		std::optional<aria::Announcement> _announcement;
		uint64_t _announcementSerial = 0;

		friend class Application;
		friend class aria::SnapshotBuilder;
	};

	auto useSurface() -> Surface*;
}
