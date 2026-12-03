#pragma once
#include "core/Element.h"
#include "core/ElementEvents.h"
#include "core/NodeRef.h"
#include "input/InputTypes.h"
#include "style/StyleEnums.h"
#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace mocca::behaviors
{
	struct RovingFocusOptions
	{
		styles::Orientation Orientation = styles::Orientation::Vertical;
		bool Loop = true;
		int PageSize = 10;
		std::function<void(std::size_t, ::mocca::detail::NodeId)> OnFocusChange;
	};

	struct RovingFocusItem
	{
		FocusMode Focus = FocusMode::Program;
		EventView Events;
	};

	class RovingFocus
	{
	public:
		RovingFocus() = default;

		[[nodiscard]] auto Events() const -> EventView;
		auto Item(NodeRef* ref, bool disabled = false) -> RovingFocusItem;

		void
		FocusFirst(FocusReason reason = FocusReason::Programmatic);
		void FocusLast(FocusReason reason = FocusReason::Programmatic);
		void FocusIndex(
			std::size_t index,
			FocusReason reason = FocusReason::Programmatic
		);

		[[nodiscard]] auto ActiveIndex() const -> int;
		[[nodiscard]] auto ActiveNode() const -> ::mocca::detail::NodeId;
		[[nodiscard]] auto Count() const -> std::size_t;

	private:
		struct State;

		explicit RovingFocus(std::shared_ptr<State> state)
			: _state(std::move(state))
		{
		}

		static auto FocusedIndex(const State& state) -> int;
		static auto
		NextEnabled(const State& state, int current, int delta, bool wrap)
			-> int;
		static auto
		FocusIndex(State& state, int index, FocusReason reason) -> bool;
		static auto Move(State& state, int delta, bool wrap) -> bool;
		static auto Edge(State& state, bool last) -> bool;
		static auto Page(State& state, int count) -> bool;
		static void Key(State& state, KeyEvent& event);

		friend auto useRovingFocus(RovingFocusOptions options) -> RovingFocus;

		std::shared_ptr<State> _state;
	};

	struct TypeaheadItem
	{
		std::string Text;
		bool Disabled = false;
	};

	struct TypeaheadOptions
	{
		std::vector<TypeaheadItem> Items;
		int CurrentIndex = -1;
		double TimeoutMs = 500.0;
		bool Enabled = true;
		std::function<void(std::size_t, const TypeaheadItem&)> OnMatch;
	};

	class Typeahead
	{
	public:
		Typeahead() = default;

		auto Handle(TextEvent& event) -> bool;
		void Reset();

		[[nodiscard]] auto Buffer() const -> std::string_view;
		[[nodiscard]] auto Events() const -> EventView;

	private:
		struct State;

		explicit Typeahead(std::shared_ptr<State> state)
			: _state(std::move(state))
		{
		}

		static auto
		FindPrefix(const State& state, std::string_view prefix, int from)
			-> int;
		static auto Handle(State& state, const TextEvent& event) -> bool;
		static void Reset(State& state);

		friend auto useTypeahead(TypeaheadOptions options) -> Typeahead;

		std::shared_ptr<State> _state;
	};

	struct FocusScopeOptions
	{
		NodeRef* Ref = nullptr;
		NodeRef* InitialFocus = nullptr;
		NodeRef* RestoreFocus = nullptr;
		bool Active = true;
		bool Trap = false;
		bool AutoFocus = false;
		bool Restore = true;
	};

	class FocusScope
	{
	public:
		FocusScope() = default;

		[[nodiscard]] auto Events() const -> EventView;

		void Activate();
		void Deactivate();
		void FocusFirst();
		void Recover();

	private:
		struct State;

		explicit FocusScope(std::shared_ptr<State> state)
			: _state(std::move(state))
		{
		}

		static auto Contains(const State& state, ::mocca::detail::NodeId id)
			-> bool;
		static void TrapTab(State& state, KeyEvent& event);

		friend auto useFocusScope(FocusScopeOptions options) -> FocusScope;

		std::shared_ptr<State> _state;
	};

	auto useRovingFocus(RovingFocusOptions options = {}) -> RovingFocus;
	auto useTypeahead(TypeaheadOptions options = {}) -> Typeahead;
	auto useFocusScope(FocusScopeOptions options = {}) -> FocusScope;
	auto useFocusVisible(NodeRef* ref) -> bool;
}
