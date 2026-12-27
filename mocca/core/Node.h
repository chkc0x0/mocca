#pragma once
#include "Element.h"
#include "core/Api.h"
#include "Selector.h"
#include "States.h"
#include "gfx/Canvas.h"
#include "yoga/YGNode.h"
#include "style/ComputedStyle.h"
#include "anim/Curve.h"
#include "anim/Spring.h"
#include <atomic>
#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>

namespace mocca
{
	class Surface;

	namespace styles
	{
		struct BoxVisual;
	}
}

namespace mocca::detail
{
	extern mc_api std::atomic<NodeId> nextNodeId;

	enum class HitTestFilter : std::uint8_t
	{
		Pointer,
		Wheel,
	};

	struct ActiveTransition
	{
	public:
		styles::StyleProperty Prop = styles::StyleProperty::None;
		styles::StyleEntry From;
		styles::StyleEntry Goal;
		float Elapsed = 0.0F;
		float Duration = 0.0F;
		float Progress = 0.0F;
		float Delay = 0.0F;
		float RepeatDelay = 0.0F;
		std::int32_t Repeat = 0;
		anim::RepeatType RepeatType = anim::RepeatType::Loop;
		std::int32_t Iteration = 0;
		std::uint64_t Seq = 0;
		anim::Curve Curve{};
		anim::SpringState Spring{};
	};

	struct PartTransitionState
	{
	public:
		styles::StyleId Current = styles::DefaultStyleId;
		std::vector<ActiveTransition> Transitions;
		bool Initialized = false;
	};

	struct FlipTiming
	{
	public:
		bool Armed = false;
		float Duration = 0.2F;
		anim::Curve Curve{};

		constexpr auto operator==(const FlipTiming&) const -> bool = default;
	};

	struct FlipState
	{
	public:
		bool Active = false;
		bool HasPrev = false;
		Vector2 Offset{};
		Vector2 From{};
		Vector2 PrevRelPos{};
		float Elapsed = 0.0F;
		anim::Curve Curve{};
		float Duration = 0.0F;
		anim::SpringState SpringX{};
		anim::SpringState SpringY{};
	};

	enum class NodeLife : std::uint8_t
	{
		Alive = 0,
		Zombie = 1,
		Dead = 2,
	};

	struct ZombieData
	{
		std::vector<std::unique_ptr<Node>> Children;

		Vector2 Offset{.X = 0.0F, .Y = 0.0F};
		Vector2 Size{.X = 0.0F, .Y = 0.0F};
		std::size_t Index = 0;

		double Deadline = 0.0;

		bool ClosingRendered = false;
		bool Retired = false;
	};

	struct Node
	{
		Node();
		~Node();

		NodeId Id;
		ElementKey Key = mc_keyNone;
		std::string ElementId;
		std::string Classes;
		styles::SheetScope Sheet;
		InViewSpec InView;

		std::vector<std::unique_ptr<Node>> Children;
		std::variant<
			std::monostate,
			TextElement,
			ComponentElement,
			FragmentElement,
			PathElement>
			Kind;

		std::vector<std::uint64_t> CustomStates;

		Node* Parent = nullptr;
		std::size_t SiblingOrder = 0;
		class Surface* Surface = nullptr;
		YGNodeRef YogaNode{nullptr};

		styles::StyleList InlineStyle;
		styles::StyleSet Declared;
		styles::StyleList RuntimeStyle;
		std::vector<std::function<bool(const std::vector<ActiveTransition>&)>>
			RuntimeWatchers;
		struct TransitionListener
		{
			EventType Type = EventType::TransitionComplete;
			styles::StyleProperty Property = styles::StyleProperty::None;
			std::function<void(const TransitionEvent&)> Callback;
		};
		std::vector<TransitionListener> TransitionListeners;
		styles::StyleId Style = styles::DefaultStyleId;
		std::vector<ActiveTransition> Transitions;

		bool Styled = false;
		uint8_t DepGroups = styles::InheritedGroupBit;
		uint8_t UnitDeps = 0;
		uint8_t ChangedGroups = 0;
		bool StyleDirty = false;
		bool YogaDirty = true;
		uint64_t TextStamp = 0;
		bool DecoDirty = true;

		bool SubtreeStyleDirty = true;
		bool SubtreeGeometryDirty = true;
		bool ChildrenDirty = true;
		bool SubtreeHasParts = false;
		bool InViewVisible = false;
		bool InViewTracked = false;

		NodeLife Life = NodeLife::Alive;
		bool SubtreeWantsZombie = false;
		FocusMode Focus = FocusMode::None;
		bool SelfLayoutTransitioning = false;

		float DecoWidth = -1.0F;
		float DecoHeight = -1.0F;
		std::uint32_t States = 0;
		int Holds = 0;
		FlipState Flip;
		FlipTiming InheritedFlip;

		std::unique_ptr<styles::BoxVisual> Deco;
		std::unique_ptr<ZombieData> Ghosts;

		Vector2 ScrollOffset{.X = 0, .Y = 0};
		Vector2 LayoutPos{.X = 0, .Y = 0};
		Vector2 LayoutSize{.X = -1.0F, .Y = -1.0F};
		Vector2 RelPos{.X = 0, .Y = 0};
		FlipTiming FlipCfg;
		Rectangle SubtreeBounds{};
		Rectangle ContentBounds{};

		std::shared_ptr<const gfx::Path> Shape;

		std::shared_ptr<EventView> Events;
		aria::A11y A11y = nullptr;
		PartList Parts;
		std::unordered_map<std::uint64_t, PartTransitionState> PartTransitions;

		void MarkStyleUp()
		{
			SubtreeStyleDirty = true;
			for (Node* n = Parent; n != nullptr && !n->SubtreeStyleDirty;
				 n = n->Parent)
			{
				n->SubtreeStyleDirty = true;
			}
		}

		void MarkGeometryUp()
		{
			SubtreeGeometryDirty = true;
			for (Node* n = Parent; n != nullptr && !n->SubtreeGeometryDirty;
				 n = n->Parent)
			{
				n->SubtreeGeometryDirty = true;
			}
		}

		void MarkHasPartsUp()
		{
			SubtreeHasParts = true;
			for (Node* n = Parent; n != nullptr && !n->SubtreeHasParts;
				 n = n->Parent)
			{
				n->SubtreeHasParts = true;
			}
		}

		void MarkChildrenDirty()
		{
			ChildrenDirty = true;

			if (YogaNode == nullptr)
			{
				for (Node* n = Parent; n != nullptr; n = n->Parent)
				{
					if (n->YogaNode != nullptr)
					{
						n->ChildrenDirty = true;
						break;
					}
				}
			}

			MarkGeometryUp();
		}

		[[nodiscard]] auto IsBox() const -> bool
		{
			return std::holds_alternative<std::monostate>(Kind);
		}
		[[nodiscard]] auto IsText() const -> bool
		{
			return std::holds_alternative<TextElement>(Kind);
		}
		[[nodiscard]] auto IsComponent() const -> bool
		{
			return std::holds_alternative<ComponentElement>(Kind);
		}

		[[nodiscard]] auto IsZombie() const -> bool
		{
			return Life == NodeLife::Zombie;
		}

		[[nodiscard]] auto HasGhosts() const -> bool
		{
			return Ghosts != nullptr;
		}
		[[nodiscard]] auto IsFragment() const -> bool
		{
			return std::holds_alternative<FragmentElement>(Kind);
		}
		[[nodiscard]] auto IsPath() const -> bool
		{
			return std::holds_alternative<PathElement>(Kind);
		}
		[[nodiscard]] auto IsTransparent() const -> bool
		{
			return IsComponent() || IsFragment();
		}

		[[nodiscard]] auto NodeKind() const -> std::string_view;

		[[nodiscard]] auto HasClass(std::string_view name) const -> bool;

		[[nodiscard]] auto HasState(std::string_view name) const -> bool;
		[[nodiscard]] auto HasStates(std::uint32_t bits) const -> bool
		{
			return (States & bits) == bits;
		}
		void SetState(ElementState state, bool on = true);
		void SetState(std::string_view name, bool on = true);

		[[nodiscard]] auto Matches(const Selector& selector) const -> bool;
		[[nodiscard]] auto
		MatchesPart(const Part& part, const Selector& selector) const -> bool;

		[[nodiscard]] auto FindPart(ElementKey name) const -> const Part*;

		[[nodiscard]] auto PreviousSibling() const -> Node*;
		[[nodiscard]] auto NextSibling() const -> Node*;
		[[nodiscard]] auto SiblingIndex() const -> std::ptrdiff_t;

		[[nodiscard]] auto Closest(const Selector& selector) -> Node*;

		[[nodiscard]] auto QuerySelector(const Selector& selector) -> Node*;
		auto QuerySelectorAll(const Selector& selector) const
			-> std::vector<Node*>;

		void RequestZombie();
		void AddZombieHold(int count = 1);
		void ReleaseZombie();
		void Revive();
		[[nodiscard]] auto ZombieHolds() const -> int;
		void SetZombieDeadline(double atMs) const;

		static void DetachChild(std::unique_ptr<Node> child);

		static auto ReviveChild(Node* parent, const Element& element)
			-> std::unique_ptr<Node>;

		auto TickGhost(
			double nowMs,
			double dt,
			const styles::ComputedStyle& parentStyle
		) -> bool;

		void RenderClosingFrame();
		void KillZombie();
		void ResyncZombieGeometry();

		void SyncYogaChildren();
		static auto BuildNodeTree(const Element& element)
			-> std::unique_ptr<Node>;
		void BuildYogaTree();
		void UpdateSubtreeBounds();
		auto AdvanceFlips(double dt, bool suppressStart, bool& anyActive)
			-> bool;
		void ApplyLayoutStyles() const;
		void RefreshUnitDeps();
		void ComputeStyle(
			const styles::ComputedStyle& parentComputed,
			double dt,
			uint8_t parentChangedGroups,
			FlipTiming parentFlip = {}
		);
		auto AdvanceTransitions(
			styles::ComputedStyle& current,
			styles::ComputedStyle& goal,
			double dt,
			const styles::ComputedStyle& parent,
			const styles::detail::UnitContext& unitContext
		) -> std::uint8_t;

		void
		DispatchTransitionEvent(EventType type, const TransitionEvent& event);
		void AdvancePartTransitions(double dt, bool& anyActive);

		[[nodiscard]] auto ResolvePartStyle(const Part& part) const
			-> styles::StyleList;
		auto FindTransition(styles::StyleProperty prop) -> ActiveTransition*;
		void RemoveTransition(styles::StyleProperty prop);

		[[nodiscard]] auto ResolveStyle() const -> const styles::ComputedStyle&;

		[[nodiscard]] auto GetX() const -> float;
		[[nodiscard]] auto GetY() const -> float;

		static auto ReconcileChildren(
			std::vector<std::unique_ptr<Node>> old,
			std::span<const Element> kids,
			Node* parent
		) -> std::vector<std::unique_ptr<Node>>;

		static auto Reconcile(
			std::unique_ptr<Node> oldNode,
			const Element* newElement
		) -> std::unique_ptr<Node>;

		void Print(int depth = 0) const;
		void Paint(
			gfx::Canvas& canvas,
			const Rectangle& cull,
			float parentOpacity = 1.0F
		);
		auto ResolveDecoration(float w, float h) -> const styles::BoxVisual*;

		static auto HitTest(
			Node* root,
			float x,
			float y,
			HitTestFilter filter = HitTestFilter::Pointer
		) -> Node*;
		static auto FindNodeById(Node* root, NodeId id) -> Node*;
		static auto FindById(Node* root, std::string_view elementId) -> Node*;

	private:
		void _resolveDecoration(float w, float h);

		void _reviveFromGhost();

		static auto ReconcileChildrenSlow(
			std::vector<std::unique_ptr<Node>> oldChildren,
			std::span<const Element> childElements,
			Node* parent
		) -> std::vector<std::unique_ptr<Node>>;
	};
}
