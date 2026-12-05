#pragma once
#include "behaviors/Collection.h"
#include "behaviors/State.h"
#include "core/ElementEvents.h"
#include "core/Hooks.h"
#include "core/NodeRef.h"
#include "input/InputTypes.h"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace mocca::behaviors
{
	enum class SelectionMode : uint8_t
	{
		Replace,
		Toggle,
		Range,
	};

	[[nodiscard]] auto selectionModeFromModifiers(
		const Modifiers& mods,
		SelectionMode fallback = SelectionMode::Replace
	) -> SelectionMode;

	[[nodiscard]] auto selectionOrderFromCollection(
		const Collection& collection
	) -> std::vector<std::uint64_t>;

	template <class T> struct SelectionOptions;

	template <class T> class Selection
	{
	public:
		Selection() = default;

		[[nodiscard]] auto Selected() const -> const std::vector<T>&
		{
			static const std::vector<T> Empty;
			if (_state == nullptr || !_state->Selected.has_value())
			{
				return Empty;
			}
			return _state->Selected->Current();
		}

		[[nodiscard]] auto Count() const -> std::size_t
		{
			return Selected().size();
		}

		[[nodiscard]] auto Empty() const -> bool
		{
			return Selected().empty();
		}

		[[nodiscard]] auto Contains(const T& item) const -> bool
		{
			const auto& selected = Selected();
			return std::any_of(
				selected.begin(),
				selected.end(),
				[&item](const T& value) -> bool
				{ return changeEquals(value, item); }
			);
		}

		[[nodiscard]] auto Anchor() const -> std::optional<T>
		{
			if (_state == nullptr || !_state->SetAnchor.has_value())
			{
				return std::nullopt;
			}
			return (*_state->SetAnchor).Current();
		}

		[[nodiscard]] auto Active() const -> std::optional<T>
		{
			if (_state == nullptr || !_state->SetActive.has_value())
			{
				return std::nullopt;
			}
			return (*_state->SetActive).Current();
		}

		[[nodiscard]] auto Mode() const -> SelectionMode
		{
			return _state != nullptr ? _state->Mode : SelectionMode::Replace;
		}

		[[nodiscard]] auto Order() const -> const std::vector<T>&
		{
			static const std::vector<T> Empty;
			return _state != nullptr ? _state->Order : Empty;
		}

		[[nodiscard]] auto IndexOf(const T& item) const -> int
		{
			const auto& order = Order();
			for (std::size_t i = 0; i < order.size(); ++i)
			{
				if (changeEquals(order[i], item))
				{
					return static_cast<int>(i);
				}
			}
			return -1;
		}

		auto Select(const T& item, ChangeDetails& details) const -> bool
		{
			return Select(item, Mode(), details);
		}

		auto
		Select(const T& item, SelectionMode mode, ChangeDetails& details) const
			-> bool
		{
			switch (mode)
			{
			case SelectionMode::Replace:
				SetAnchor(item);
				SetActive(item);
				return SetSelected(std::vector<T>{item}, details);
			case SelectionMode::Toggle:
				return Toggle(item, details);
			case SelectionMode::Range:
				return ExtendTo(item, false, details);
			}

			return false;
		}

		auto Toggle(const T& item, ChangeDetails& details) const -> bool
		{
			std::vector<T> next = Selected();
			auto it = std::find_if(
				next.begin(),
				next.end(),
				[&item](const T& value) -> bool
				{ return changeEquals(value, item); }
			);

			if (it != next.end())
			{
				next.erase(it);
			}
			else
			{
				next.push_back(item);
			}

			SetAnchor(item);
			SetActive(item);
			return SetSelected(std::move(next), details);
		}

		auto
		ExtendTo(const T& item, bool additive, ChangeDetails& details) const
			-> bool
		{
			auto anchor = Anchor();
			int first = anchor.has_value() ? IndexOf(*anchor) : -1;
			int last = IndexOf(item);
			if (first < 0 || last < 0)
			{
				return Select(item, SelectionMode::Replace, details);
			}

			if (first > last)
			{
				std::swap(first, last);
			}

			const auto& order = Order();
			std::vector<T> range;
			range.reserve(last - first + 1);
			for (int i = first; i <= last; ++i)
			{
				range.push_back(order[static_cast<std::size_t>(i)]);
			}

			if (additive)
			{
				std::vector<T> merged = Selected();
				for (const auto& value : range)
				{
					bool present = std::any_of(
						merged.begin(),
						merged.end(),
						[&value](const T& entry) -> bool
						{ return changeEquals(entry, value); }
					);
					if (!present)
					{
						merged.push_back(value);
					}
				}
				range = std::move(merged);
			}

			SetActive(item);
			return SetSelected(std::move(range), details);
		}

		auto SetSelected(std::vector<T> items, ChangeDetails& details) const
			-> bool
		{
			if (_state == nullptr || !_state->Selected.has_value())
			{
				return false;
			}
			return _state->Selected->Set(std::move(items), details);
		}

		auto Add(const std::vector<T>& items, ChangeDetails& details) const
			-> bool
		{
			std::vector<T> next = Selected();
			for (const auto& item : items)
			{
				bool present = std::any_of(
					next.begin(),
					next.end(),
					[&item](const T& value) -> bool
					{ return changeEquals(value, item); }
				);
				if (!present)
				{
					next.push_back(item);
				}
			}
			return SetSelected(std::move(next), details);
		}

		auto Remove(const std::vector<T>& items, ChangeDetails& details) const
			-> bool
		{
			std::vector<T> next = Selected();
			std::erase_if(
				next,
				[&items](const T& value) -> bool
				{
					return std::any_of(
						items.begin(),
						items.end(),
						[&value](const T& item) -> bool
						{ return changeEquals(value, item); }
					);
				}
			);
			return SetSelected(std::move(next), details);
		}

		auto SelectAll(ChangeDetails& details) const -> bool
		{
			const auto& order = Order();
			if (order.empty())
			{
				return false;
			}
			return SetSelected(order, details);
		}

		auto Clear(ChangeDetails& details) const -> bool
		{
			return SetSelected({}, details);
		}

		void SetAnchor(std::optional<T> item) const
		{
			if (_state != nullptr && _state->SetAnchor.has_value())
			{
				(*_state->SetAnchor)(std::move(item));
			}
		}

		void SetActive(std::optional<T> item) const
		{
			if (_state != nullptr && _state->SetActive.has_value())
			{
				(*_state->SetActive)(std::move(item));
			}
		}

	private:
		struct State
		{
			std::optional<ControllableState<std::vector<T>>> Selected;
			std::optional<StateSetter<std::optional<T>>> SetAnchor;
			std::optional<StateSetter<std::optional<T>>> SetActive;
			std::vector<T> Order;
			SelectionMode Mode = SelectionMode::Replace;
		};

		explicit Selection(std::shared_ptr<State> state)
			: _state(std::move(state))
		{
		}

		template <class U>
		friend auto useSelection(SelectionOptions<U> options) -> Selection<U>;

		std::shared_ptr<State> _state;
	};

	template <class T> struct SelectionOptions
	{
		std::optional<std::vector<T>> Value;
		std::vector<T> DefaultValue;
		std::function<void(const std::vector<T>&, ChangeDetails&)> OnChange;
		std::vector<T> Order;
		SelectionMode Mode = SelectionMode::Replace;
	};

	template <class T>
	auto useSelection(SelectionOptions<T> options) -> Selection<T>
	{
		auto stateRef =
			mocca::useRef<std::shared_ptr<typename Selection<T>::State>>();
		if (stateRef.Current == nullptr)
		{
			stateRef.Current = std::make_shared<typename Selection<T>::State>();
		}

		auto state = stateRef.Current;
		state->Mode = options.Mode;
		state->Order = std::move(options.Order);

		auto [anchor, setAnchor] = mocca::useState<std::optional<T>>(
			std::nullopt
		);
		auto [active, setActive] = mocca::useState<std::optional<T>>(
			std::nullopt
		);
		(void)anchor;
		(void)active;

		state->SetAnchor = setAnchor;
		state->SetActive = setActive;

		state->Selected = useControllableState<std::vector<T>>({
			.Value = std::move(options.Value),
			.DefaultValue = std::move(options.DefaultValue),
			.OnChange = std::move(options.OnChange),
		});

		return Selection<T>{state};
	}

	enum class LassoOperation : uint8_t
	{
		Replace,
		Add,
		Subtract,
	};

	[[nodiscard]] auto lassoOperationFromModifiers(const Modifiers& mods)
		-> LassoOperation;

	struct LassoOptions
	{
		NodeRef* Container = nullptr;
		bool AutoScroll = true;
		float ScrollEdge = 24.0F;
		float ScrollStep = 16.0F;
		float ScrollSpeed = 600.0F;
		std::function<void(
			const std::vector<std::uint64_t>&,
			LassoOperation,
			ChangeDetails&
		)>
			OnSelect;
	};

	class Lasso
	{
	public:
		Lasso() = default;

		[[nodiscard]] auto Events() const -> EventView;
		[[nodiscard]] auto Rect() const -> Rectangle;
		[[nodiscard]] auto Active() const -> bool;
		[[nodiscard]] auto Dragging() const -> bool;
		[[nodiscard]] auto Hits() const -> const std::vector<std::uint64_t>&;
		[[nodiscard]] auto Operation() const -> LassoOperation;

		void Item(std::uint64_t id, NodeRef* ref, bool disabled = false);
		void Cancel();
		void Update(double dt);

	private:
		struct State;

		explicit Lasso(std::shared_ptr<State> state) : _state(std::move(state))
		{
		}

		static void Refresh(State& state, Rectangle box);
		static void Commit(State& state);
		static void AutoScroll(State& state, Vector2 point, float distance);
		static auto ScrollBy(NodeRef* container, Vector2 delta) -> bool;

		friend auto useLasso(LassoOptions options) -> Lasso;

		std::shared_ptr<State> _state;
	};

	auto useLasso(LassoOptions options = {}) -> Lasso;

	inline auto applyLassoSelection(
		Selection<std::uint64_t>& selection,
		const std::vector<std::uint64_t>& hits,
		LassoOperation operation,
		ChangeDetails& details
	) -> bool
	{
		switch (operation)
		{
		case LassoOperation::Replace:
			return selection.SetSelected(hits, details);
		case LassoOperation::Add:
			return selection.Add(hits, details);
		case LassoOperation::Subtract:
			return selection.Remove(hits, details);
		}

		return false;
	}
}
