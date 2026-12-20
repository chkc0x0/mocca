#include "behaviors/Focus.h"
#include "behaviors/Utils.h"
#include "core/Context.h"
#include "core/Hooks.h"
#include "core/Node.h"
#include "core/Surface.h"
#include <algorithm>
#include <utility>

namespace mocca::behaviors
{
	auto startsWithFold(std::string_view text, std::string_view prefix) -> bool
	{
		if (prefix.size() > text.size())
		{
			return false;
		}

		for (std::size_t i = 0; i < prefix.size(); ++i)
		{
			if (foldAscii(text[i]) != foldAscii(prefix[i]))
			{
				return false;
			}
		}

		return true;
	}

	struct RovingFocus::State
	{
		struct Item
		{
			NodeRef* Ref = nullptr;
			bool Disabled = false;
		};

		std::vector<Item> Items;
		std::vector<Item> PrevItems;
		int ActiveIndex = -1;
		int TabStop = -1;
		bool FirstEnabled = false;
		class Surface* Surface = nullptr;
		styles::Orientation Orientation = styles::Orientation::Vertical;
		bool Loop = true;
		int PageSize = 10;
		std::function<void(std::size_t, detail::NodeId)> OnFocusChange;
	};

	auto RovingFocus::FocusedIndex(const State& state) -> int
	{
		for (std::size_t i = 0; i < state.Items.size(); ++i)
		{
			auto* ref = state.Items[i].Ref;
			if (ref != nullptr && ref->IsFocused())
			{
				return static_cast<int>(i);
			}
		}

		return -1;
	}

	auto RovingFocus::NextEnabled(
		const State& state,
		int current,
		int delta,
		bool wrap
	) -> int
	{
		auto count = static_cast<int>(state.Items.size());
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
				if (!wrap)
				{
					return -1;
				}
				index = 0;
			}
			if (index < 0)
			{
				if (!wrap)
				{
					return -1;
				}
				index = count - 1;
			}

			if (!state.Items[static_cast<std::size_t>(index)].Disabled)
			{
				return index;
			}
		}

		return -1;
	}

	auto RovingFocus::FocusIndex(State& state, int index, FocusReason reason)
		-> bool
	{
		if (index < 0 || std::cmp_greater_equal(index ,state.Items.size()))
		{
			return false;
		}

		auto& item = state.Items[static_cast<std::size_t>(index)];
		if (item.Disabled || item.Ref == nullptr)
		{
			return false;
		}

		auto id = item.Ref->Id();
		if (id == 0)
		{
			return false;
		}

		state.ActiveIndex = index;

		if (state.Surface != nullptr)
		{
			state.Surface->FocusNode(id, reason);
		}
		else
		{
			item.Ref->Focus(reason);
		}

		if (state.OnFocusChange)
		{
			state.OnFocusChange(static_cast<std::size_t>(index), id);
		}

		return true;
	}

	auto RovingFocus::Move(State& state, int delta, bool wrap) -> bool
	{
		auto current = FocusedIndex(state);
		auto next = NextEnabled(state, current, delta, wrap);
		if (next < 0)
		{
			return false;
		}

		return FocusIndex(state, next, FocusReason::Keyboard);
	}

	auto RovingFocus::Edge(State& state, bool last) -> bool
	{
		auto count = static_cast<int>(state.Items.size());
		for (int step = 0; step < count; ++step)
		{
			int index = last ? count - 1 - step : step;
			if (!state.Items[static_cast<std::size_t>(index)].Disabled)
			{
				return FocusIndex(state, index, FocusReason::Keyboard);
			}
		}

		return false;
	}

	auto RovingFocus::Page(State& state, int count) -> bool
	{
		if (count == 0)
		{
			return false;
		}

		int delta = count > 0 ? 1 : -1;
		int steps = count > 0 ? count : -count;
		int current = FocusedIndex(state);
		int moved = 0;

		for (int step = 0; step < steps; ++step)
		{
			int next = NextEnabled(state, current, delta, false);
			if (next < 0 || next == current)
			{
				break;
			}

			current = next;
			++moved;
		}

		if (moved == 0)
		{
			return false;
		}

		return FocusIndex(state, current, FocusReason::Keyboard);
	}

	void RovingFocus::Key(State& state, KeyEvent& event)
	{
		if (event.EventType == KeyEvent::Type::Up)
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
				handled = Move(state, -1, state.Loop);
			}
			break;
		case KeyCode::Down:
			if (state.Orientation == styles::Orientation::Vertical)
			{
				handled = Move(state, 1, state.Loop);
			}
			break;
		case KeyCode::Left:
			if (state.Orientation == styles::Orientation::Horizontal)
			{
				handled = Move(state, -1, state.Loop);
			}
			break;
		case KeyCode::Right:
			if (state.Orientation == styles::Orientation::Horizontal)
			{
				handled = Move(state, 1, state.Loop);
			}
			break;
		case KeyCode::Home:
			handled = Edge(state, false);
			break;
		case KeyCode::End:
			handled = Edge(state, true);
			break;
		case KeyCode::PageDown:
			handled = Page(state, state.PageSize);
			break;
		case KeyCode::PageUp:
			handled = Page(state, -state.PageSize);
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

	auto RovingFocus::Events() const -> EventView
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

		return events;
	}

	auto RovingFocus::Item(NodeRef* ref, bool disabled) -> RovingFocusItem
	{
		RovingFocusItem result;
		auto state = _state;
		if (state == nullptr)
		{
			return result;
		}

		auto index = static_cast<int>(state->Items.size());
		state->Items.push_back({.Ref = ref, .Disabled = disabled});

		bool isTab = false;
		if (!disabled)
		{
			if (state->TabStop >= 0)
			{
				isTab = index == state->TabStop;
			}
			else if (!state->FirstEnabled)
			{
				state->FirstEnabled = true;
				isTab = true;
			}
		}

		result.Focus = disabled ? FocusMode::None
								: (isTab ? FocusMode::Tab : FocusMode::Program);
		result.Events.Add(
			mocca::on(
				mocca::events::Focus,
				[state, index](FocusEvent&) -> void
				{ state->ActiveIndex = index; }
			)
		);

		return result;
	}

	void RovingFocus::FocusFirst(FocusReason reason)
	{
		if (_state == nullptr)
		{
			return;
		}

		auto count = static_cast<int>(_state->Items.size());
		for (int step = 0; step < count; ++step)
		{
			if (!_state->Items[static_cast<std::size_t>(step)].Disabled)
			{
				FocusIndex(*_state, step, reason);
				return;
			}
		}
	}

	void RovingFocus::FocusLast(FocusReason reason)
	{
		if (_state == nullptr)
		{
			return;
		}

		auto count = static_cast<int>(_state->Items.size());
		for (int step = 0; step < count; ++step)
		{
			int index = count - 1 - step;
			if (!_state->Items[static_cast<std::size_t>(index)].Disabled)
			{
				FocusIndex(*_state, index, reason);
				return;
			}
		}
	}

	void RovingFocus::FocusIndex(std::size_t index, FocusReason reason)
	{
		if (_state != nullptr)
		{
			FocusIndex(*_state, static_cast<int>(index), reason);
		}
	}

	auto RovingFocus::ActiveIndex() const -> int
	{
		return _state != nullptr ? _state->ActiveIndex : -1;
	}

	auto RovingFocus::ActiveNode() const -> detail::NodeId
	{
		if (_state == nullptr || _state->ActiveIndex < 0 ||
			std::cmp_greater_equal(_state->ActiveIndex ,_state->Items.size()))
		{
			return 0;
		}

		auto* ref =
			_state->Items[static_cast<std::size_t>(_state->ActiveIndex)].Ref;
		return ref != nullptr ? ref->Id() : 0;
	}

	auto RovingFocus::Count() const -> std::size_t
	{
		return _state != nullptr ? _state->Items.size() : 0;
	}

	struct Typeahead::State
	{
		std::vector<TypeaheadItem> Items;
		int CurrentIndex = -1;
		double TimeoutMs = 500.0;
		bool Enabled = true;
		std::function<void(std::size_t, const TypeaheadItem&)> OnMatch;
		Context* Ctx = nullptr;

		std::string Buffer;
		double LastTimeMs = 0.0;
		int SearchFrom = 0;
		int LastMatch = -1;
	};

	auto
	Typeahead::FindPrefix(const State& state, std::string_view prefix, int from)
		-> int
	{
		auto count = static_cast<int>(state.Items.size());
		if (count == 0 || prefix.empty())
		{
			return -1;
		}

		from = ((from % count) + count) % count;

		for (int step = 0; step < count; ++step)
		{
			int index = (from + step) % count;
			const auto& item = state.Items[static_cast<std::size_t>(index)];
			if (item.Disabled || item.Text.empty())
			{
				continue;
			}

			if (startsWithFold(item.Text, prefix))
			{
				return index;
			}
		}

		return -1;
	}

	auto Typeahead::Handle(State& state, const TextEvent& event) -> bool
	{
		if (!state.Enabled || event.EventType != TextEvent::Type::Commit ||
			event.Text.empty() || state.Items.empty())
		{
			return false;
		}

		auto count = static_cast<int>(state.Items.size());
		double now = state.Ctx != nullptr ? state.Ctx->TimeMs() : 0.0;
		bool timedOut = state.TimeoutMs > 0.0 &&
						(now - state.LastTimeMs) > state.TimeoutMs;

		bool wasRepeat = !state.Buffer.empty() &&
						 std::all_of(
							 state.Buffer.begin(),
							 state.Buffer.end(),
							 [c = state.Buffer.front()](char value) -> bool
							 { return value == c; }
						 );

		auto resetSearch = [&]() -> void
		{
			int origin = state.LastMatch >= 0 ? state.LastMatch
											  : state.CurrentIndex;
			state.Buffer.clear();
			state.LastMatch = -1;
			state.SearchFrom = origin >= 0 ? (origin + 1) % count : 0;
		};

		if (state.Buffer.empty() || timedOut ||
			(wasRepeat && state.Buffer.size() > 1 &&
			 event.Text.front() != state.Buffer.front()))
		{
			resetSearch();
		}

		state.LastTimeMs = now;

		bool repeating = event.Text.size() == 1 && !state.Buffer.empty() &&
						 wasRepeat &&
						 state.Buffer.front() == event.Text.front();

		if (repeating)
		{
			state.Buffer.push_back(event.Text.front());
			int from = state.LastMatch >= 0 ? state.LastMatch + 1
											: state.SearchFrom;
			int index = FindPrefix(state, event.Text, from);
			if (index < 0)
			{
				return false;
			}

			state.LastMatch = index;
			if (state.OnMatch)
			{
				state.OnMatch(
					static_cast<std::size_t>(index),
					state.Items[static_cast<std::size_t>(index)]
				);
			}
			return true;
		}

		state.Buffer += event.Text;
		int index = FindPrefix(state, state.Buffer, state.SearchFrom);

		if (index < 0 && event.Text.size() == 1)
		{
			resetSearch();
			state.Buffer = event.Text;
			index = FindPrefix(state, state.Buffer, state.SearchFrom);
		}

		if (index < 0)
		{
			return false;
		}

		state.LastMatch = index;
		if (state.OnMatch)
		{
			state.OnMatch(
				static_cast<std::size_t>(index),
				state.Items[static_cast<std::size_t>(index)]
			);
		}
		return true;
	}

	auto Typeahead::Handle(TextEvent& event) -> bool
	{
		if (_state == nullptr)
		{
			return false;
		}

		return Handle(*_state, event);
	}

	void Typeahead::Reset(State& state)
	{
		state.Buffer.clear();
		state.LastMatch = -1;
		state.SearchFrom = 0;
		state.LastTimeMs = 0.0;
	}

	void Typeahead::Reset()
	{
		if (_state != nullptr)
		{
			Reset(*_state);
		}
	}

	auto Typeahead::Buffer() const -> std::string_view
	{
		return _state != nullptr ? std::string_view(_state->Buffer)
								 : std::string_view{};
	}

	auto Typeahead::Events() const -> EventView
	{
		EventView events;
		auto state = _state;
		if (state == nullptr)
		{
			return events;
		}

		events.Add(
			mocca::on(
				mocca::events::TextInput,
				[state](TextEvent& event) -> void { Handle(*state, event); }
			)
		);
		events.Add(
			mocca::on(
				mocca::events::PointerDown,
				[state](PointerEvent&) -> void { Reset(*state); }
			)
		);

		return events;
	}

	struct FocusScope::State
	{
		NodeRef* Ref = nullptr;
		NodeRef* InitialFocus = nullptr;
		NodeRef* RestoreFocus = nullptr;
		class Surface* Surface = nullptr;
		bool Active = true;
		bool Trap = false;
		bool AutoFocus = false;
		bool Restore = true;

		detail::NodeId SavedNode = 0;
		class Surface* SavedSurface = nullptr;
		bool Saved = false;
		detail::NodeId LastInside = 0;
	};

	auto FocusScope::Contains(const State& state, detail::NodeId id) -> bool
	{
		auto root = state.Ref != nullptr ? state.Ref->Id() : 0;
		if (state.Surface == nullptr || root == 0 || id == 0)
		{
			return false;
		}

		auto* node = detail::Node::FindNodeById(state.Surface->Tree(), id);
		for (auto* current = node; current != nullptr;
			 current = current->Parent)
		{
			if (current->Id == root)
			{
				return true;
			}
		}

		return false;
	}

	void FocusScope::TrapTab(State& state, KeyEvent& event)
	{
		if (!state.Active || !state.Trap ||
			event.EventType == KeyEvent::Type::Up)
		{
			return;
		}

		if (event.Code != KeyCode::Tab)
		{
			return;
		}

		if (event.Mods.Ctrl || event.Mods.Alt || event.Mods.Meta)
		{
			return;
		}

		auto root = state.Ref != nullptr ? state.Ref->Id() : 0;
		if (state.Surface == nullptr || root == 0)
		{
			return;
		}

		bool backward = event.Mods.Shift;
		auto focused = state.Surface->GetFocusedNode();

		bool moved = false;
		if (Contains(state, focused))
		{
			moved = state.Surface->FocusNextWithin(root, backward, true);
		}
		else
		{
			moved = state.Surface->FocusEdgeWithin(root, backward);
		}

		if (moved)
		{
			event.PreventDefault = true;
			event.StopPropagation = true;
		}
	}

	auto FocusScope::Events() const -> EventView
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
				[state](KeyEvent& event) -> void { TrapTab(*state, event); }
			)
		);
		events.Add(
			mocca::on(
				mocca::events::KeyRepeat,
				[state](KeyEvent& event) -> void { TrapTab(*state, event); }
			)
		);

		return events;
	}

	void FocusScope::Activate()
	{
		if (_state == nullptr || !_state->Active || _state->Saved)
		{
			return;
		}

		auto* surface = _state->Surface;
		if (surface == nullptr)
		{
			return;
		}

		_state->SavedNode = surface->GetFocusedNode();
		_state->SavedSurface = surface;
		_state->Saved = true;
		_state->LastInside = 0;

		if (_state->AutoFocus)
		{
			FocusFirst();
		}
	}

	void FocusScope::Deactivate()
	{
		if (_state == nullptr || !_state->Saved)
		{
			return;
		}

		auto node = _state->SavedNode;
		auto* surface = _state->SavedSurface;

		_state->Saved = false;
		_state->SavedNode = 0;
		_state->SavedSurface = nullptr;
		_state->LastInside = 0;

		if (!_state->Restore)
		{
			return;
		}

		if (_state->RestoreFocus != nullptr)
		{
			surface = _state->RestoreFocus->Surface();
			node = _state->RestoreFocus->Id();
		}

		if (surface == nullptr || node == 0 ||
			surface->GetState() != SurfaceState::Alive)
		{
			return;
		}

		surface->FocusNode(node, FocusReason::Programmatic);
	}

	void FocusScope::FocusFirst()
	{
		if (_state == nullptr || _state->Surface == nullptr)
		{
			return;
		}

		if (_state->InitialFocus != nullptr && _state->InitialFocus->Id() != 0)
		{
			_state->Surface->FocusNode(
				_state->InitialFocus->Id(),
				FocusReason::Keyboard
			);
			return;
		}

		auto root = _state->Ref != nullptr ? _state->Ref->Id() : 0;
		if (root != 0)
		{
			_state->Surface->FocusEdgeWithin(root, false);
		}
	}

	void FocusScope::Recover()
	{
		if (_state == nullptr || !_state->Active || !_state->Trap ||
			_state->Surface == nullptr)
		{
			return;
		}

		auto root = _state->Ref != nullptr ? _state->Ref->Id() : 0;
		if (root == 0)
		{
			return;
		}

		auto focused = _state->Surface->GetFocusedNode();
		if (Contains(*_state, focused))
		{
			_state->LastInside = focused;
			return;
		}

		if (_state->LastInside == 0)
		{
			return;
		}

		if (detail::Node::FindNodeById(
				_state->Surface->Tree(),
				_state->LastInside
			) != nullptr)
		{
			_state->Surface->FocusNode(
				_state->LastInside,
				FocusReason::Keyboard
			);
			return;
		}

		_state->LastInside = 0;
		_state->Surface->FocusEdgeWithin(root, false);
	}

	auto useRovingFocus(RovingFocusOptions options) -> RovingFocus
	{
		auto slot = mocca::useRef<std::shared_ptr<RovingFocus::State>>();
		if (slot.Current == nullptr)
		{
			slot.Current = std::make_shared<RovingFocus::State>();
		}

		auto state = slot.Current;

		state->PrevItems = std::move(state->Items);
		state->Items.clear();
		state->Surface = mocca::useContext()->CurrentSurface();
		state->Orientation = options.Orientation;
		state->Loop = options.Loop;
		state->PageSize = options.PageSize;
		state->OnFocusChange = std::move(options.OnFocusChange);

		int focused = -1;
		for (std::size_t i = 0; i < state->PrevItems.size(); ++i)
		{
			auto* ref = state->PrevItems[i].Ref;
			if (ref != nullptr && ref->IsFocused())
			{
				focused = static_cast<int>(i);
				break;
			}
		}

		if (focused >= 0)
		{
			state->ActiveIndex = focused;
		}

		auto count = static_cast<int>(state->PrevItems.size());
		if (state->ActiveIndex < 0 || state->ActiveIndex >= count ||
			state->PrevItems[static_cast<std::size_t>(state->ActiveIndex)]
				.Disabled)
		{
			state->ActiveIndex = -1;
		}

		state->TabStop = state->ActiveIndex;
		state->FirstEnabled = false;

		return RovingFocus{state};
	}

	auto useTypeahead(TypeaheadOptions options) -> Typeahead
	{
		auto slot = mocca::useRef<std::shared_ptr<Typeahead::State>>();
		if (slot.Current == nullptr)
		{
			slot.Current = std::make_shared<Typeahead::State>();
		}

		auto state = slot.Current;

		state->Items = std::move(options.Items);
		state->CurrentIndex = options.CurrentIndex;
		state->TimeoutMs = options.TimeoutMs;
		state->Enabled = options.Enabled;
		state->OnMatch = std::move(options.OnMatch);
		state->Ctx = mocca::useContext();

		return Typeahead{state};
	}

	auto useFocusScope(FocusScopeOptions options) -> FocusScope
	{
		auto slot = mocca::useRef<std::shared_ptr<FocusScope::State>>();
		if (slot.Current == nullptr)
		{
			slot.Current = std::make_shared<FocusScope::State>();
		}

		auto state = slot.Current;
		state->Ref = options.Ref;
		state->InitialFocus = options.InitialFocus;
		state->RestoreFocus = options.RestoreFocus;
		state->Surface = mocca::useContext()->CurrentSurface();
		state->Active = options.Active;
		state->Trap = options.Trap;
		state->AutoFocus = options.AutoFocus;
		state->Restore = options.Restore;

		auto scope = FocusScope{state};

		mocca::useEffect(
			[scope]() mutable -> mocca::CleanupFn
			{
				scope.Activate();
				return [scope]() mutable -> void { scope.Deactivate(); };
			},
			mocca::deps(options.Active)
		);

		mocca::useLayoutEffect([scope]() mutable -> void { scope.Recover(); });

		return scope;
	}

	auto useFocusVisible(NodeRef* ref) -> bool
	{
		return ref != nullptr && ref->IsFocusVisible();
	}
}
