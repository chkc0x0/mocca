#include "behaviors/Listbox.h"
#include "behaviors/Focus.h"
#include "behaviors/Slot.h"
#include "core/HookFrame.h"
#include "core/Hooks.h"
#include "core/Surface.h"
#include <utility>

namespace mocca::behaviors
{
	struct Listbox::State
	{
		::mocca::behaviors::Collection Items;
		std::uint64_t Instance = 0;
		std::optional<ControllableState<std::uint64_t>> Selection;
		std::optional<StateSetter<int>> SetActiveIndex;
		int ActiveIndex = -1;
		bool VirtualFocus = true;
		bool SelectionFollowsFocus = true;
		bool Loop = true;
		int PageSize = 10;
		styles::Orientation Orientation = styles::Orientation::Vertical;
		class Surface* Surface = nullptr;
		class Typeahead Typeahead;
		SlotRegistry Slots;
		SlotId OptionSlot{};
		std::function<void(int, const CollectionItem*)> OnActiveChange;
		std::function<void(std::uint64_t, ChangeDetails&)> OnCommit;
	};

	auto firstEnabled(const ::mocca::behaviors::Collection& items) -> int
	{
		for (std::size_t i = 0; i < items.Count(); ++i)
		{
			if (!items.ItemAt(i)->Disabled)
			{
				return static_cast<int>(i);
			}
		}
		return -1;
	}

	auto Listbox::Collection() const -> const ::mocca::behaviors::Collection&
	{
		static const ::mocca::behaviors::Collection Empty;
		return _state != nullptr ? _state->Items : Empty;
	}

	auto Listbox::ActiveIndex() const -> int
	{
		return _state != nullptr ? _state->ActiveIndex : -1;
	}

	auto Listbox::ActiveItem() const -> const CollectionItem*
	{
		if (_state == nullptr)
		{
			return nullptr;
		}
		return _state->Items.ItemAt(
			static_cast<std::size_t>(_state->ActiveIndex)
		);
	}

	auto Listbox::ActiveId() const -> std::uint64_t
	{
		const auto* item = ActiveItem();
		return item != nullptr ? item->Id : 0;
	}

	auto Listbox::Value() const -> std::uint64_t
	{
		if (_state == nullptr || !_state->Selection.has_value())
		{
			return 0;
		}
		return _state->Selection->Value();
	}

	auto Listbox::VirtualFocus() const -> bool
	{
		return _state != nullptr && _state->VirtualFocus;
	}

	auto Listbox::Count() const -> std::size_t
	{
		return Collection().Count();
	}

	auto Listbox::InstanceId() const -> std::uint64_t
	{
		return _state != nullptr ? _state->Instance : 0;
	}

	auto Listbox::ItemDomId(std::uint64_t itemId) const -> std::uint64_t
	{
		if (_state == nullptr)
		{
			return 0;
		}
		return aria::relationshipId(
			_state->Instance,
			_state->OptionSlot.Value,
			itemId
		);
	}

	auto Listbox::ActiveDescendantId() const -> std::uint64_t
	{
		return ItemDomId(ActiveId());
	}

	auto Listbox::ContainerA11y(std::string name) const -> aria::A11y
	{
		if (_state == nullptr)
		{
			return a11y(aria::Role::ListBox, std::move(name));
		}

		return a11y({
			.Role = aria::Role::ListBox,
			.Id = aria::relationshipId(
				_state->Instance,
				_state->OptionSlot.Value,
				0
			),
			.Name = std::move(name),
			.Selected = _state->Selection.has_value() &&
								_state->Selection->Value() != 0
							? std::optional<bool>(true)
							: std::nullopt,
			.Orientation = _state->Orientation ==
								   styles::Orientation::Horizontal
							   ? aria::Orientation::Horizontal
							   : aria::Orientation::Vertical,
			.ActiveDescendant = ActiveDescendantId(),
		});
	}

	void Listbox::SetActiveIndex(State& state, int index, bool focus)
	{
		auto count = static_cast<int>(state.Items.Count());
		if (index < -1 || index >= count)
		{
			return;
		}

		state.ActiveIndex = index;
		if (state.SetActiveIndex.has_value())
		{
			(*state.SetActiveIndex)(index);
		}

		const auto* item = state.Items.ItemAt(static_cast<std::size_t>(index));
		if (state.OnActiveChange)
		{
			state.OnActiveChange(index, item);
		}

		if (focus && !state.VirtualFocus && state.Surface != nullptr &&
			item != nullptr && state.OptionSlot.Value != 0)
		{
			auto node = state.Slots.FindNode(state.OptionSlot, item->Id);
			if (node != 0)
			{
				state.Surface->FocusNode(node, FocusReason::Keyboard);
			}
		}
	}

	auto Listbox::NextEnabled(const State& state, int current, int delta) -> int
	{
		auto count = static_cast<int>(state.Items.Count());
		if (count == 0 || delta == 0)
		{
			return -1;
		}

		int index = current;
		for (int step = 0; step < count; ++step)
		{
			index += delta;
			if (index >= count)
			{
				if (!state.Loop)
				{
					return -1;
				}
				index = 0;
			}
			if (index < 0)
			{
				if (!state.Loop)
				{
					return -1;
				}
				index = count - 1;
			}

			if (!state.Items.ItemAt(static_cast<std::size_t>(index))->Disabled)
			{
				return index;
			}
		}

		return -1;
	}

	auto Listbox::Edge(const State& state, bool last) -> int
	{
		auto count = static_cast<int>(state.Items.Count());
		for (int step = 0; step < count; ++step)
		{
			int index = last ? count - 1 - step : step;
			if (!state.Items.ItemAt(static_cast<std::size_t>(index))->Disabled)
			{
				return index;
			}
		}
		return -1;
	}

	auto Listbox::Page(const State& state, int count) -> int
	{
		if (count == 0)
		{
			return -1;
		}

		int delta = count > 0 ? 1 : -1;
		int steps = count > 0 ? count : -count;
		int current = state.ActiveIndex;
		int moved = 0;

		for (int step = 0; step < steps; ++step)
		{
			int next = NextEnabled(state, current, delta);
			if (next < 0 || next == current)
			{
				break;
			}
			current = next;
			++moved;
		}

		return moved == 0 ? -1 : current;
	}

	void
	Listbox::Commit(State& state, std::uint64_t itemId, ChangeSource source)
	{
		if (!state.Selection.has_value() || itemId == 0)
		{
			return;
		}

		ChangeDetails details{
			.Reason = ChangeReason::Select,
			.Source = source,
		};
		state.Selection->Set(itemId, details);

		if (details.Canceled)
		{
			return;
		}

		if (state.OnCommit)
		{
			state.OnCommit(itemId, details);
		}
	}

	auto Listbox::Step(State& state, int delta) -> bool
	{
		auto current = state.ActiveIndex;
		if (current < 0)
		{
			current = firstEnabled(state.Items) - delta;
		}

		auto next = NextEnabled(state, current, delta);
		if (next < 0)
		{
			return false;
		}

		MoveTo(state, next);
		return true;
	}

	auto Listbox::MoveTo(State& state, int index) -> bool
	{
		if (index < 0)
		{
			return false;
		}

		SetActiveIndex(state, index, true);

		if (state.SelectionFollowsFocus)
		{
			const auto* item = state.Items.ItemAt(
				static_cast<std::size_t>(index)
			);
			if (item != nullptr)
			{
				Commit(state, item->Id);
			}
		}

		return true;
	}

	void Listbox::Key(State& state, KeyEvent& event)
	{
		if (!state.VirtualFocus && event.EventType == KeyEvent::Type::Up)
		{
			return;
		}

		if (event.Mods.Ctrl || event.Mods.Alt || event.Mods.Meta)
		{
			return;
		}

		bool handled = false;
		switch (event.Code)
		{
		case KeyCode::Up:
			if (state.Orientation == styles::Orientation::Vertical)
			{
				handled = Step(state, -1);
			}
			break;
		case KeyCode::Down:
			if (state.Orientation == styles::Orientation::Vertical)
			{
				handled = Step(state, 1);
			}
			break;
		case KeyCode::Left:
			if (state.Orientation == styles::Orientation::Horizontal)
			{
				handled = Step(state, -1);
			}
			break;
		case KeyCode::Right:
			if (state.Orientation == styles::Orientation::Horizontal)
			{
				handled = Step(state, 1);
			}
			break;
		case KeyCode::Home:
			handled = MoveTo(state, Edge(state, false));
			break;
		case KeyCode::End:
			handled = MoveTo(state, Edge(state, true));
			break;
		case KeyCode::PageDown:
			handled = MoveTo(state, Page(state, state.PageSize));
			break;
		case KeyCode::PageUp:
			handled = MoveTo(state, Page(state, -state.PageSize));
			break;
		case KeyCode::Enter:
		case KeyCode::Space:
			if (event.EventType == KeyEvent::Type::Down)
			{
				auto id =
					state.ActiveIndex >= 0
						? state.Items
							  .ItemAt(
								  static_cast<std::size_t>(state.ActiveIndex)
							  )
							  ->Id
						: 0;
				if (id != 0)
				{
					Commit(state, id);
				}
				handled = true;
			}
			break;
		default:
			break;
		}

		if (handled)
		{
			event.PreventDefault = true;
			event.StopPropagation = true;
		}
	}

	auto Listbox::Events() const -> EventView
	{
		EventView events;
		auto state = _state;
		if (state == nullptr)
		{
			return events;
		}

		events.Add(
			mocca::on(
				mocca::events::KeyDown,
				[state](KeyEvent& event) -> void { Key(*state, event); }
			)
		);
		events.Add(
			mocca::on(
				mocca::events::KeyRepeat,
				[state](KeyEvent& event) -> void { Key(*state, event); }
			)
		);
		events.Add(
			mocca::on(
				mocca::events::TextInput,
				[state](TextEvent& event) -> void
				{ state->Typeahead.Handle(event); }
			)
		);
		events.Add(
			mocca::on(
				mocca::events::PointerDown,
				[state](PointerEvent&) -> void { state->Typeahead.Reset(); }
			)
		);
		events.Add(
			mocca::on(
				mocca::events::Focus,
				[state](FocusEvent&) -> void
				{
					if (state->ActiveIndex >= 0)
					{
						return;
					}

					int start = -1;
					if (state->Selection.has_value())
					{
						start = state->Items.IndexOfId(
							state->Selection->Value()
						);
					}
					if (start < 0)
					{
						start = firstEnabled(state->Items);
					}
					if (start >= 0)
					{
						SetActiveIndex(*state, start, false);
					}
				}
			)
		);

		return events;
	}

	auto Listbox::Item(std::size_t index, NodeRef* ref) -> ListboxItemPart
	{
		ListboxItemPart out;
		auto state = _state;
		if (state == nullptr)
		{
			return out;
		}

		const auto* item = state->Items.ItemAt(index);
		if (item == nullptr)
		{
			return out;
		}

		bool selected = state->Selection.has_value() &&
						state->Selection->Value() == item->Id;

		out.A11y = a11y({
			.Role = aria::Role::ListBoxOption,
			.Id = ItemDomId(item->Id),
			.Name = item->Text,
			.Disabled = item->Disabled,
			.Selected = selected,
			.PositionInSet = static_cast<int>(index) + 1,
			.SizeOfSet = static_cast<int>(state->Items.Count()),
		});
		out.Focus = state->VirtualFocus ? FocusMode::None : FocusMode::Program;

		state->Slots
			.Register(state->OptionSlot, item->Id, ref, state->Instance);

		auto itemId = item->Id;
		auto disabled = item->Disabled;
		out.Events.Add(
			mocca::on(
				mocca::events::PointerDown,
				[state, itemId, disabled](PointerEvent& ev) -> void
				{
					if (disabled || ev.Button != 0)
					{
						return;
					}

					auto idx = state->Items.IndexOfId(itemId);
					if (idx >= 0)
					{
						SetActiveIndex(*state, idx, false);
					}
					Commit(*state, itemId, ChangeSource::Pointer);
				}
			)
		);

		return out;
	}

	void Listbox::SetActive(std::uint64_t itemId)
	{
		if (_state == nullptr)
		{
			return;
		}

		auto index = _state->Items.IndexOfId(itemId);
		if (index >= 0)
		{
			SetActiveIndex(*_state, index, true);
		}
	}

	void Listbox::Move(int delta)
	{
		if (_state != nullptr)
		{
			Step(*_state, delta);
		}
	}

	void Listbox::FocusFirst()
	{
		if (_state == nullptr)
		{
			return;
		}
		auto index = Edge(*_state, false);
		if (index >= 0)
		{
			SetActiveIndex(*_state, index, true);
		}
	}

	void Listbox::FocusLast()
	{
		if (_state == nullptr)
		{
			return;
		}
		auto index = Edge(*_state, true);
		if (index >= 0)
		{
			SetActiveIndex(*_state, index, true);
		}
	}

	void Listbox::SelectActive()
	{
		if (_state != nullptr && _state->ActiveIndex >= 0)
		{
			const auto* item = _state->Items.ItemAt(
				static_cast<std::size_t>(_state->ActiveIndex)
			);
			if (item != nullptr)
			{
				Commit(*_state, item->Id);
			}
		}
	}

	void Listbox::Select(std::uint64_t itemId)
	{
		if (_state != nullptr)
		{
			Commit(*_state, itemId);
		}
	}

	auto useListbox(ListboxOptions options) -> Listbox
	{
		auto slotRef = mocca::useRef<std::shared_ptr<Listbox::State>>();
		if (slotRef.Current == nullptr)
		{
			slotRef.Current = std::make_shared<Listbox::State>();
		}

		auto state = slotRef.Current;

		auto& frame = mocca::detail::currentFrame();
		state->Instance = frame.Component;
		state->OptionSlot = slot("listbox.option");
		state->Surface = mocca::useContext()->CurrentSurface();
		state->VirtualFocus = options.VirtualFocus;
		state->SelectionFollowsFocus = options.SelectionFollowsFocus;
		state->Loop = options.Loop;
		state->PageSize = options.PageSize;
		state->Orientation = options.Orientation;
		state->OnActiveChange = std::move(options.OnActiveChange);
		state->OnCommit = std::move(options.OnCommit);

		state->Items = std::move(options.Items);
		state->Slots.Clear();

		for (const auto& item : state->Items.Items())
		{
			if (item.Id == 0)
			{
				mc_warning(
					"listbox: item '{}' uses id 0, which is reserved to mean "
					"\"no selection\" and can never be selected",
					item.Text
				);
				break;
			}
		}

		auto [activeIndex, setActiveIndex] = mocca::useState(-1);
		state->SetActiveIndex = setActiveIndex;
		state->ActiveIndex = activeIndex;
		if (state->ActiveIndex < -1 ||
			std::cmp_greater_equal(state->ActiveIndex, state->Items.Count()))
		{
			state->ActiveIndex = -1;
		}

		state->Selection = useControllableState<std::uint64_t>({
			.Value = options.Value,
			.DefaultValue = options.DefaultValue,
			.OnChange = std::move(options.OnChange),
		});

		std::vector<TypeaheadItem> typeaheadItems;
		typeaheadItems.reserve(state->Items.Count());
		for (const auto& item : state->Items.Items())
		{
			typeaheadItems.push_back({
				.Text = item.Text,
				.Disabled = item.Disabled,
			});
		}

		state->Typeahead = useTypeahead({
			.Items = std::move(typeaheadItems),
			.CurrentIndex = state->ActiveIndex,
			.TimeoutMs = options.TypeaheadTimeoutMs,
			.Enabled = options.TypeaheadEnabled,
			.OnMatch = [raw = state.get()](
						   std::size_t index,
						   const TypeaheadItem&
					   ) -> void
			{
				Listbox::SetActiveIndex(*raw, static_cast<int>(index), false);
				const auto* item = raw->Items.ItemAt(index);
				if (raw->SelectionFollowsFocus && item != nullptr)
				{
					Listbox::Commit(*raw, item->Id, ChangeSource::Text);
				}
			},
		});

		return Listbox{state};
	}
}
