#include "widgets/Accordion.h"
#include "core/Context.h"
#include "core/Hooks.h"
#include "core/Node.h"
#include "core/NodeRef.h"
#include "core/Surface.h"
#include "core/Timer.h"
#include "style/StyleBuilder.h"
#include "style/StyleHelpers.h"
#include "utils/Color.h"
#include "widgets/ComponentTypes.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <memory>
#include <utility>

namespace mocca::widgets
{
	namespace
	{
		constexpr std::uint64_t SlotTrigger = 1;
		constexpr std::uint64_t SlotPanel = 2;

		constexpr Color TriggerText{0xfafafa};
		constexpr Color TriggerTextDisabled{0x7f7f7f};
		constexpr Color HoverWash{255, 255, 255, 14};
		constexpr Color FocusRing{0x5c8bff};

		auto SameText(const std::string& a, std::string_view b) -> bool
		{
			return std::string_view(a) == b;
		}

		auto Contains(
			const std::vector<std::string>& list,
			std::string_view value
		) -> bool
		{
			return std::ranges::any_of(
				list,
				[value](const std::string& item) -> bool
				{ return SameText(item, value); }
			);
		}

		auto JoinValue(const std::vector<std::string>& value) -> std::string
		{
			std::string out;
			for (const auto& item : value)
			{
				if (!out.empty())
				{
					out += ", ";
				}
				out += item;
			}

			return out;
		}

		auto RemoveValue(std::vector<std::string>& list, std::string_view value)
			-> void
		{
			std::erase_if(
				list,
				[value](const std::string& item) -> bool
				{ return SameText(item, value); }
			);
		}
	}

	struct AccordionItemRecord
	{
		std::string Value;
		NodeRef ItemNode;
		NodeRef TriggerNode;
		NodeRef PanelNode;
		NodeRef ContentNode;

		bool Disabled = false;
		bool TriggerDisabled = false;
		bool KeepMounted = false;
		int Index = -1;

		bool LastOpen = false;
		bool Holding = false;
		float Measured = 0.0F;
		float RenderedHeight = -1.0F;
		bool MeasuredOnce = false;

		std::function<void(bool, behaviors::ChangeDetails&)> OnOpenChange;
		std::function<void(bool)> OnOpenChangeComplete;
	};

	struct AccordionState : behaviors::Primitive
	{
		bool Multiple = false;
		bool Collapsible = true;
		bool Disabled = false;
		bool KeepMounted = false;
		bool Debug = false;

		std::uint64_t Instance = 0;

		std::function<const std::vector<std::string>&()> Read;
		std::function<bool(
			std::vector<std::string>,
			behaviors::ChangeReason,
			behaviors::ChangeDetails*
		)>
			Commit;

		std::unordered_map<std::string, AccordionItemRecord> Items;
		std::unordered_map<detail::NodeId, std::string> ByNode;
		std::vector<std::string> Order;

		[[nodiscard]] auto IsOpen(std::string_view value) const -> bool
		{
			return Read != nullptr && Contains(Read(), value);
		}

		[[nodiscard]] auto IndexOf(std::string_view value) const -> int
		{
			for (auto i = 0; std::cmp_less(i, Order.size()); ++i)
			{
				if (SameText(Order[static_cast<std::size_t>(i)], value))
				{
					return i;
				}
			}

			return -1;
		}

		[[nodiscard]] auto Record(std::string_view value)
			-> AccordionItemRecord*
		{
			return std::addressof(Items[std::string(value)]);
		}
	};

	struct AccordionItemContext : behaviors::Primitive
	{
		std::string Value;
		int Index = -1;
		int Count = 0;
		bool Open = false;
		bool Disabled = false;
		std::uint64_t TriggerId = 0;
		std::uint64_t PanelId = 0;
	};

	auto accordionStateKey() -> const behaviors::PrimitiveKey<AccordionState>&
	{
		static behaviors::PrimitiveKey<AccordionState> key{"accordion"};
		return key;
	}

	auto accordionItemKey()
		-> const behaviors::PrimitiveKey<AccordionItemContext>&
	{
		static behaviors::PrimitiveKey<AccordionItemContext> key{
			"accordion-item"
		};
		return key;
	}

	namespace
	{
		auto CollectItems(
			detail::Node* node,
			const AccordionState& st,
			std::vector<std::string>& out
		) -> void
		{
			if (node == nullptr)
			{
				return;
			}

			if (auto it = st.ByNode.find(node->Id); it != st.ByNode.end())
			{
				out.push_back(it->second);
			}

			for (const auto& child : node->Children)
			{
				CollectItems(child.get(), st, out);
			}
		}
	}

	namespace
	{
		auto NodeOf(NodeRef& ref) -> detail::Node*
		{
			auto* surface = ref.Surface();
			if (surface == nullptr || ref.Id() == 0)
			{
				return nullptr;
			}

			return detail::Node::FindNodeById(surface->Tree(), ref.Id());
		}

		auto TreeContains(const detail::Node* node, detail::NodeId id) -> bool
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
				if (TreeContains(child.get(), id))
				{
					return true;
				}
			}

			return false;
		}

		auto Transitioning(AccordionItemRecord& record) -> bool
		{
			auto* node = NodeOf(record.PanelNode);
			return node != nullptr &&
				   node->FindTransition(styles::StyleProperty::Height) !=
					   nullptr;
		}

		auto ReturnFocusToTrigger(AccordionItemRecord& record) -> void
		{
			auto* panel = NodeOf(record.PanelNode);
			auto* surface = record.PanelNode.Surface();
			if (panel == nullptr || surface == nullptr)
			{
				return;
			}

			auto focused = surface->GetFocusedNode();
			if (focused == 0 || !TreeContains(panel, focused))
			{
				return;
			}

			if (record.TriggerNode.Valid())
			{
				record.TriggerNode.Focus(FocusReason::Keyboard);
			}
		}
	}

	auto Accordion_t::_render(const AccordionProps& props) const -> Element
	{
		using namespace styles;

		auto* hookNode = useNode();
		auto* node = props.Ref != nullptr ? props.Ref : hookNode;

		auto state = behaviors::useControllableState<std::vector<std::string>>({
			.Value = props.Value,
			.DefaultValue = props.DefaultValue,
			.OnChange = props.OnValueChange,
		});

		auto shared = behaviors::useProvidePrimitive(
			accordionStateKey(),
			[]() -> std::shared_ptr<AccordionState>
			{ return std::make_shared<AccordionState>(); }
		);

		auto* st = shared.Instance();
		st->Multiple = props.Multiple;
		st->Collapsible = props.Collapsible;
		st->Disabled = props.Disabled;
		st->KeepMounted = props.KeepMounted;
		st->Debug = props.Debug;
		st->Instance = static_cast<std::uint64_t>(shared.Id());

		st->Read = [state]() -> const std::vector<std::string>&
		{ return state.Current(); };

		st->Commit = [state, st](
						 std::vector<std::string> next,
						 behaviors::ChangeReason reason,
						 behaviors::ChangeDetails* out
					 ) -> bool
		{
			if (st->Disabled)
			{
				return false;
			}

			std::vector<std::string> normalized;
			for (auto& value : next)
			{
				if (value.empty() || Contains(normalized, value))
				{
					continue;
				}

				normalized.push_back(std::move(value));

				if (!st->Multiple)
				{
					break;
				}
			}

			const auto& current = state.Current();
			if (normalized == current)
			{
				return false;
			}

			behaviors::ChangeDetails details{};
			details.Reason = reason;

			for (const auto& value : st->Order)
			{
				auto it = st->Items.find(value);
				if (it == st->Items.end() || it->second.OnOpenChange == nullptr)
				{
					continue;
				}

				bool was = Contains(current, value);
				bool willBe = Contains(normalized, value);
				if (was == willBe)
				{
					continue;
				}

				it->second.OnOpenChange(willBe, details);

				if (details.Canceled)
				{
					if (out != nullptr)
					{
						*out = details;
					}

					return false;
				}
			}

			bool changed = state.Set(normalized, details);

			if (out != nullptr)
			{
				*out = details;
			}

			if (!changed)
			{
				return false;
			}

			if (st->Debug)
			{
				mc_debug(
					"accordion: [{}] -> [{}] ({})",
					JoinValue(current),
					JoinValue(normalized),
					behaviors::changeReasonToString(reason)
				);
			}

			st->Notify();
			return true;
		};

		props.Controller._link->State = behaviors::PrimitiveRef<AccordionState>{
			shared.Shared()
		};

		useLayoutEffect(
			[st, node]() -> void
			{
				if (st == nullptr || node == nullptr)
				{
					return;
				}

				st->ByNode.clear();
				for (auto& [Value, record] : st->Items)
				{
					if (record.ItemNode.Valid())
					{
						st->ByNode[record.ItemNode.Id()] = Value;
					}
				}

				std::vector<std::string> order;
				CollectItems(useCtx()->FindNodeById(node->Id()), *st, order);

				if (order == st->Order)
				{
					return;
				}

				st->Order = std::move(order);

				for (auto i = 0; i < static_cast<int>(st->Order.size()); ++i)
				{
					st->Items[st->Order[static_cast<std::size_t>(i)]].Index = i;
				}

				st->Notify();
			}
		);

		return box({
			.A11y = props.A11y,
			.Style =
				{
					FlexDirection(FlexDirections::Column),
					AlignItems(Alignment::Stretch),
				},
			.Children = props.Children,
			.Ref = node,
		});
	}

	auto Accordion_t::Item_t::_render(const AccordionItemProps& props) const
		-> Element
	{
		using namespace styles;

		auto* st = behaviors::usePrimitive(accordionStateKey());
		auto* hookNode = useNode();
		auto* node = props.Ref != nullptr ? props.Ref : hookNode;

		auto generated = useRef<std::string>();
		if (generated.Current.empty())
		{
			static std::atomic<std::uint64_t> counter{0};
			generated.Current =
				"accordion-item-" +
				std::to_string(counter.fetch_add(1, std::memory_order_relaxed));
		}

		std::string value = props.Value.empty() ? generated.Current
												: props.Value;

		auto item = behaviors::useProvidePrimitive(
			accordionItemKey(),
			[]() -> std::shared_ptr<AccordionItemContext>
			{ return std::make_shared<AccordionItemContext>(); }
		);

		auto* ctx = item.Instance();
		auto* record = st != nullptr ? st->Record(value) : nullptr;

		bool open = st != nullptr && st->IsOpen(value);
		bool disabled = props.Disabled || (st != nullptr && st->Disabled);

		ctx->Value = value;
		ctx->Open = open;
		ctx->Disabled = disabled;
		ctx->Index = st != nullptr ? st->IndexOf(value) : -1;
		ctx->Count = st != nullptr ? static_cast<int>(st->Order.size()) : 0;
		ctx->TriggerId = aria::relationshipId(
			st != nullptr ? st->Instance : 0,
			SlotTrigger,
			aria::id(value)
		);
		ctx->PanelId = aria::relationshipId(
			st != nullptr ? st->Instance : 0,
			SlotPanel,
			aria::id(value)
		);

		if (record != nullptr)
		{
			record->Value = value;
			record->Disabled = disabled;
			record->OnOpenChange = props.OnOpenChange;
			record->OnOpenChangeComplete = props.OnOpenChangeComplete;
		}

		if (record != nullptr)
		{
			if (!open && record->LastOpen)
			{
				record->Holding = true;
			}

			record->LastOpen = open;
		}

		if (record != nullptr)
		{
			if (auto* self = useCtx()->FindNodeById(
					::mocca::detail::currentFrame().Component
				);
				self != nullptr)
			{
				record->ItemNode = NodeRef::FromNode(self);
				st->ByNode[self->Id] = value;
			}
		}

		node->SetState(ElementState::Open, open);
		node->SetState(ElementState::Disabled, disabled);
		node->SetState("closed", !open);

		return box({
			.A11y = props.A11y,
			.Style =
				{
					FlexDirection(FlexDirections::Column),
					AlignItems(Alignment::Stretch),
					FlexShrink(0.0F),
				},
			.Children = props.Children,
			.Ref = node,
		});
	}

	auto Accordion_t::Header_t::_render(const AccordionHeaderProps& props) const
		-> Element
	{
		using namespace styles;

		auto* item = behaviors::usePrimitive(accordionItemKey());
		auto* hookNode = useNode();
		auto* node = props.Ref != nullptr ? props.Ref : hookNode;

		bool open = item != nullptr && item->Open;
		bool disabled = item != nullptr && item->Disabled;

		aria::A11y a11y_ = props.A11y;
		if (a11y_ == nullptr)
		{
			aria::Props ariaProps{};
			ariaProps.Role = aria::Role::Heading;
			ariaProps.Level = props.Level;

			if (item != nullptr && item->Index >= 0)
			{
				ariaProps.PositionInSet = item->Index + 1;
			}

			if (item != nullptr && item->Count > 0)
			{
				ariaProps.SizeOfSet = item->Count;
			}

			a11y_ = a11y(std::move(ariaProps));
		}

		node->SetState(ElementState::Open, open);
		node->SetState(ElementState::Disabled, disabled);
		node->SetState("closed", !open);

		return box({
			.A11y = a11y_,
			.Style =
				{
					FlexDirection(FlexDirections::Row),
					AlignItems(Alignment::Center),
					Width(percent(100)),
				},
			.Children = props.Children,
			.Ref = node,
		});
	}

	auto Accordion_t::Trigger_t::_render(
		const AccordionTriggerProps& props
	) const -> Element
	{
		using namespace styles;

		auto* st = behaviors::usePrimitive(accordionStateKey());
		auto* item = behaviors::usePrimitive(accordionItemKey());
		auto* hookNode = useNode();
		auto* node = props.Ref != nullptr ? props.Ref : hookNode;

		std::string value = item != nullptr ? item->Value : std::string{};
		bool open = item != nullptr && item->Open;
		bool itemDisabled = item != nullptr && item->Disabled;
		bool cannotClose = st != nullptr && !st->Multiple && !st->Collapsible &&
						   open;
		bool disabled = props.Disabled || itemDisabled || cannotClose;

		auto* record = (st != nullptr && !value.empty()) ? st->Record(value)
														 : nullptr;
		if (record != nullptr)
		{
			record->TriggerDisabled = disabled;
		}

		auto press = usePress({
			.Ref = node,
			.Disabled = disabled,
			.OnPress = [st, value](PointerEvent&) -> void
			{
				if (st == nullptr || st->Commit == nullptr ||
					st->Read == nullptr)
				{
					return;
				}

				auto next = st->Read();
				if (Contains(next, value))
				{
					RemoveValue(next, value);
				}
				else
				{
					if (!st->Multiple)
					{
						next.clear();
					}

					if (!value.empty())
					{
						next.push_back(value);
					}
				}

				st->Commit(
					std::move(next),
					behaviors::ChangeReason::Trigger,
					nullptr
				);
			},
		});

		useLayoutEffect(
			[record, node]() -> void
			{
				if (record == nullptr || node == nullptr)
				{
					return;
				}

				record->TriggerNode = *node;
			}
		);

		aria::A11y a11y_ = props.A11y;
		if (a11y_ == nullptr)
		{
			aria::Props ariaProps{};
			ariaProps.Role = aria::Role::Button;
			ariaProps.Expanded = open;
			ariaProps.Disabled = disabled;

			if (item != nullptr)
			{
				ariaProps.Id = item->TriggerId;
				ariaProps.Controls = {item->PanelId};

				if (item->Index >= 0)
				{
					ariaProps.PositionInSet = item->Index + 1;
				}

				if (item->Count > 0)
				{
					ariaProps.SizeOfSet = item->Count;
				}
			}

			a11y_ = a11y(std::move(ariaProps));
		}

		StyleList style = {
			FlexDirection(FlexDirections::Row),
			AlignItems(Alignment::Center),
			Width(percent(100)),
			CursorShape(
				disabled ? CursorShapeType::NotAllowed
						 : CursorShapeType::Pointer
			),
			TextColor(disabled ? TriggerTextDisabled : TriggerText),
		};

		style.AddIf(
			press.State.Hovered && !disabled,
			{BackgroundColor(HoverWash)}
		);

		style.AddIf(
			node->IsFocusVisible(),
			{
				OutlineColor(FocusRing),
				OutlineWidth(px(2)),
				OutlineOffset(px(2)),
			}
		);

		node->SetState(ElementState::Open, open);
		node->SetState(ElementState::Disabled, disabled);
		node->SetState("closed", !open);

		return box({
			.A11y = a11y_,
			.Style = std::move(style),
			.Events = std::move(press.Events),
			.Children = props.Children,
			.Ref = node,
			.Focus = FocusMode::Tab,
		});
	}

	auto Accordion_t::Panel_t::_render(const AccordionPanelProps& props) const
		-> Element
	{
		using namespace styles;

		auto* st = behaviors::usePrimitive(accordionStateKey());
		auto* item = behaviors::usePrimitive(accordionItemKey());

		auto* hookNode = useNode();
		auto* node = props.Ref != nullptr ? props.Ref : hookNode;
		auto* contentRef = std::addressof(useRef<NodeRef>().Current);

		auto [version, setVersion] = useState<int>(0);
		auto quiet = useRef<int>(0);
		auto reported = useRef<bool>(false);
		auto watcher = useRef<TimerId>(0);

		std::string value = item != nullptr ? item->Value : std::string{};
		bool open = item != nullptr && item->Open;
		bool disabled = item != nullptr && item->Disabled;
		bool keepMounted = props.KeepMounted.value_or(
			st != nullptr && st->KeepMounted
		);

		auto* record = (st != nullptr && !value.empty()) ? st->Record(value)
														 : nullptr;
		if (record != nullptr)
		{
			record->KeepMounted = keepMounted;
		}

		bool holding = record != nullptr && record->Holding;

		bool measured = record != nullptr && record->MeasuredOnce;
		bool startsOpen = open && measured &&
						  (record == nullptr || !record->PanelNode.Valid());
		float height = (open && measured && !startsOpen) ? record->Measured
														 : 0.0F;

		useLayoutEffect(
			[record, node, contentRef, open, setVersion, quiet, reported]()
				-> void
			{
				if (record == nullptr)
				{
					return;
				}

				if (node != nullptr)
				{
					record->PanelNode = *node;
				}

				record->ContentNode = *contentRef;

				if (contentRef != nullptr && contentRef->Valid())
				{
					float height = contentRef->LayoutRect().Height;
					if (!record->MeasuredOnce ||
						std::abs(height - record->Measured) > 0.5F)
					{
						record->Measured = height;
						record->MeasuredOnce = true;
						setVersion([](int count) { return count + 1; });
					}
				}

				bool animating = Transitioning(*record);
				quiet.Current = animating ? 0 : quiet.Current + 1;

				bool done = record->MeasuredOnce &&
							record->RenderedHeight != 0.0F;

				if (open && !reported.Current && done && quiet.Current >= 1)
				{
					reported.Current = true;

					if (record->OnOpenChangeComplete)
					{
						record->OnOpenChangeComplete(true);
					}
				}
				else if (!open && !animating && quiet.Current >= 1)
				{
					if (record->Holding)
					{
						record->Holding = false;
						setVersion([](int count) { return count + 1; });
					}

					if (reported.Current)
					{
						reported.Current = false;

						if (record->OnOpenChangeComplete)
						{
							record->OnOpenChangeComplete(false);
						}
					}

					ReturnFocusToTrigger(*record);
				}
			}
		);

		useEffect(
			[record, watcher, setVersion, reported]() -> std::function<void()>
			{
				bool pending = record != nullptr &&
							   (record->Holding || Transitioning(*record) ||
								!reported.Current || record->Holding);

				if (pending && watcher.Current == 0)
				{
					watcher.Current = requestFrame(
						[watcher, setVersion]() -> void
						{
							watcher.Current = 0;
							setVersion([](int count) { return count + 1; });
						}
					);
				}

				return [watcher]() -> void
				{
					if (watcher.Current != 0)
					{
						clearTimer(watcher.Current);
						watcher.Current = 0;
					}
				};
			}
		);

		if (!open && !keepMounted && !holding)
		{
			return fragment(FragmentDescriptor{});
		}

		aria::A11y a11y_ = props.A11y;
		if (a11y_ == nullptr)
		{
			aria::Props ariaProps{};
			ariaProps.Role = aria::Role::Region;
			ariaProps.Hidden = !open;

			if (item != nullptr)
			{
				ariaProps.Id = item->PanelId;
				ariaProps.LabelledBy = {item->TriggerId};
			}

			a11y_ = a11y(std::move(ariaProps));
		}

		node->SetState(ElementState::Open, open);
		node->SetState(ElementState::Disabled, disabled);
		node->SetState("closed", !open);

		if (record != nullptr)
		{
			record->RenderedHeight = height;
		}

		StyleList style = {
			Width(percent(100)),
			Overflow(OverflowType::Hidden),
			Height(px(height)),
		};

		return box({
			.A11y = a11y_,
			.Style = std::move(style),
			.Children =
				{
					box({
						.Style =
							{
								Position(PositionType::Absolute),
								Top(0),
								Left(0),
								Right(0),
								FlexDirection(FlexDirections::Column),
								AlignItems(Alignment::Stretch),
							},
						.Children = props.Children,
						.Ref = contentRef,
					}),
				},
			.Ref = node,
		});
	}

	auto AccordionController::Bound() const -> bool
	{
		return _link->State.Get() != nullptr;
	}

	auto AccordionController::GetValue() const -> std::vector<std::string>
	{
		auto* st = _link->State.Get();
		if (st == nullptr || st->Read == nullptr)
		{
			return {};
		}

		return st->Read();
	}

	auto AccordionController::IsOpen(std::string_view value) const -> bool
	{
		auto* st = _link->State.Get();
		return st != nullptr && st->IsOpen(value);
	}

	auto AccordionController::SetValue(std::vector<std::string> value) const
		-> bool
	{
		auto* st = _link->State.Get();
		if (st == nullptr || st->Commit == nullptr)
		{
			return false;
		}

		return st->Commit(
			std::move(value),
			behaviors::ChangeReason::Imperative,
			nullptr
		);
	}

	auto AccordionController::Open(std::string_view value) const -> bool
	{
		auto* st = _link->State.Get();
		if (st == nullptr || st->Commit == nullptr || st->Read == nullptr)
		{
			return false;
		}

		auto next = st->Read();
		if (!st->Multiple)
		{
			next.clear();
		}

		if (!Contains(next, value))
		{
			next.emplace_back(value);
		}

		return st->Commit(
			std::move(next),
			behaviors::ChangeReason::Imperative,
			nullptr
		);
	}

	auto AccordionController::Close(std::string_view value) const -> bool
	{
		auto* st = _link->State.Get();
		if (st == nullptr || st->Commit == nullptr || st->Read == nullptr)
		{
			return false;
		}

		const auto& current = st->Read();
		if (!Contains(current, value))
		{
			return false;
		}

		if (!st->Multiple && !st->Collapsible)
		{
			return false;
		}

		auto next = current;
		RemoveValue(next, value);

		return st->Commit(
			std::move(next),
			behaviors::ChangeReason::Imperative,
			nullptr
		);
	}

	auto AccordionController::Toggle(std::string_view value) const -> bool
	{
		return IsOpen(value) ? Close(value) : Open(value);
	}

	auto AccordionController::OpenAll() const -> bool
	{
		auto* st = _link->State.Get();
		if (st == nullptr || st->Commit == nullptr || st->Read == nullptr ||
			!st->Multiple)
		{
			return false;
		}

		auto next = st->Read();
		for (const auto& value : st->Order)
		{
			auto it = st->Items.find(value);
			if (it != st->Items.end() && it->second.Disabled)
			{
				continue;
			}

			if (!Contains(next, value))
			{
				next.push_back(value);
			}
		}

		return st->Commit(
			std::move(next),
			behaviors::ChangeReason::Imperative,
			nullptr
		);
	}

	auto AccordionController::CloseAll() const -> bool
	{
		auto* st = _link->State.Get();
		if (st == nullptr || st->Commit == nullptr || st->Read == nullptr)
		{
			return false;
		}

		if (!st->Multiple && !st->Collapsible)
		{
			return false;
		}

		return st->Commit({}, behaviors::ChangeReason::Imperative, nullptr);
	}

	void AccordionController::Focus(std::optional<std::string_view> value) const
	{
		auto* st = _link->State.Get();
		if (st == nullptr)
		{
			return;
		}

		std::string target;
		if (value.has_value())
		{
			target = std::string(*value);
		}
		else if (!st->Order.empty())
		{
			target = st->Order.front();
		}
		else
		{
			return;
		}

		auto it = st->Items.find(target);
		if (it == st->Items.end() || !it->second.TriggerNode.Valid())
		{
			return;
		}

		it->second.TriggerNode.Focus(FocusReason::Keyboard);
	}
}
