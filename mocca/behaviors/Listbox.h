#pragma once
#include "a11y/A11y.h"
#include "behaviors/Collection.h"
#include "behaviors/State.h"
#include "core/Element.h"
#include "core/ElementEvents.h"
#include "core/NodeRef.h"
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace mocca::behaviors
{
	struct ListboxOptions
	{
		std::optional<std::uint64_t> Value;
		std::uint64_t DefaultValue = 0;
		std::function<void(std::uint64_t, ChangeDetails&)> OnChange;
		std::function<void(std::uint64_t, ChangeDetails&)> OnCommit;

		Collection Items;
		styles::Orientation Orientation = styles::Orientation::Vertical;
		bool Loop = true;
		int PageSize = 10;
		bool VirtualFocus = true;
		bool SelectionFollowsFocus = true;
		bool TypeaheadEnabled = true;
		double TypeaheadTimeoutMs = 500.0;
		std::function<void(int, const CollectionItem*)> OnActiveChange;
	};

	struct ListboxItemPart
	{
		aria::A11y A11y = nullptr;
		EventView Events;
		FocusMode Focus = FocusMode::None;
	};

	class Listbox
	{
	public:
		Listbox() = default;

		[[nodiscard]] auto Collection() const -> const Collection&;
		[[nodiscard]] auto ActiveIndex() const -> int;
		[[nodiscard]] auto ActiveId() const -> std::uint64_t;
		[[nodiscard]] auto ActiveItem() const -> const CollectionItem*;
		[[nodiscard]] auto Value() const -> std::uint64_t;
		[[nodiscard]] auto VirtualFocus() const -> bool;
		[[nodiscard]] auto Count() const -> std::size_t;

		[[nodiscard]] auto InstanceId() const -> std::uint64_t;
		[[nodiscard]] auto ActiveDescendantId() const -> std::uint64_t;
		[[nodiscard]] auto ItemDomId(std::uint64_t itemId) const
			-> std::uint64_t;

		[[nodiscard]] auto ContainerA11y(std::string name = {}) const
			-> aria::A11y;

		[[nodiscard]] auto Events() const -> EventView;

		auto Item(std::size_t index, NodeRef* ref) -> ListboxItemPart;

		void SetActive(std::uint64_t itemId);
		void Move(int delta);
		void FocusFirst();
		void FocusLast();
		void SelectActive();
		void Select(std::uint64_t itemId);

	private:
		struct State;

		explicit Listbox(std::shared_ptr<State> state)
			: _state(std::move(state))
		{
		}

		static void SetActiveIndex(State& state, int index, bool focus);
		static auto MoveTo(State& state, int index) -> bool;
		static auto NextEnabled(const State& state, int current, int delta)
			-> int;
		static auto Edge(const State& state, bool last) -> int;
		static auto Page(const State& state, int count) -> int;
		static void Commit(
			State& state,
			std::uint64_t itemId,
			ChangeSource source = ChangeSource::Keyboard
		);
		static void Key(State& state, KeyEvent& event);
		static auto Step(State& state, int delta) -> bool;

		friend auto useListbox(ListboxOptions options) -> Listbox;

		std::shared_ptr<State> _state;
	};

	auto useListbox(ListboxOptions options = {}) -> Listbox;
}
