#include "behaviors/Selection.h"
#include "behaviors/PointerCapture.h"
#include "core/Context.h"
#include "core/Node.h"
#include "core/Surface.h"
#include "input/Scroll.h"
#include <utility>

namespace mocca::behaviors
{
	auto selectionModeFromModifiers(const Modifiers& mods, SelectionMode fallback)
		-> SelectionMode
	{
		if (mods.Shift)
		{
			return SelectionMode::Range;
		}
		if (mods.Ctrl || mods.Meta)
		{
			return SelectionMode::Toggle;
		}
		return fallback;
	}

	auto selectionOrderFromCollection(const Collection& collection)
		-> std::vector<std::uint64_t>
	{
		std::vector<std::uint64_t> order;
		order.reserve(collection.Count());
		for (const auto& item : collection.Items())
		{
			order.push_back(item.Id);
		}
		return order;
	}

	auto lassoOperationFromModifiers(const Modifiers& mods) -> LassoOperation
	{
		if (mods.Shift)
		{
			return LassoOperation::Add;
		}
		if (mods.Ctrl || mods.Meta || mods.Alt)
		{
			return LassoOperation::Subtract;
		}
		return LassoOperation::Replace;
	}

	struct Lasso::State
	{
		struct ItemRef
		{
			std::uint64_t Id = 0;
			NodeRef* Ref = nullptr;
			bool Disabled = false;
		};

		NodeRef* Container = nullptr;
		class Surface* Surface = nullptr;
		PointerCapture Capture;
		std::vector<ItemRef> Items;
		std::vector<std::uint64_t> Hits;
		std::vector<std::uint64_t> LastHits;
		LassoOperation Operation = LassoOperation::Replace;
		bool AutoScroll = true;
		float ScrollEdge = 24.0F;
		float ScrollStep = 16.0F;
		float ScrollSpeed = 600.0F;
		std::function<void(
			const std::vector<std::uint64_t>&,
			LassoOperation,
			ChangeDetails&)>
			OnSelect;
	};

	auto Lasso::Events() const -> EventView
	{
		EventView events;
		auto state = _state;
		if (state == nullptr)
		{
			return events;
		}

		auto surface = [state]() -> Surface*
		{
			return state->Container != nullptr ? state->Container->Surface()
											   : state->Surface;
		};
		auto node = [state]() -> ::mocca::detail::NodeId
		{ return state->Container != nullptr ? state->Container->Id() : 0; };

		events.Add(mocca::on(
			mocca::events::PointerDown,
			[state, surface, node](PointerEvent& event) -> void
			{
				if (event.Button != 0)
				{
					return;
				}

				if (!state->Capture.Begin(
						surface(),
						node(),
						event,
						PointerCaptureOptions{.Threshold = 0.0F}
					))
				{
					return;
				}

				state->Operation = lassoOperationFromModifiers(event.Mods);
				state->Hits.clear();
				state->LastHits.clear();
				Refresh(*state, {});
				Commit(*state);

				event.PreventDefault = true;
				event.StopPropagation = true;
			}
		));

		auto capture = [state, surface, node](PointerEvent& event) -> void
		{
			state->Capture.Handle(
				surface(),
				node(),
				event,
				PointerCaptureHandlers{
					.OnMove =
						[state](const PointerCaptureMove& move) -> void
					{
						AutoScroll(*state, move.Current, state->ScrollStep);
						Refresh(
							*state,
							Rectangle::FromPoints(move.Origin, move.Current)
						);
						if (state->Hits != state->LastHits)
						{
							Commit(*state);
						}
					},
					.OnEnd =
						[state](const PointerCaptureEnd& end) -> void
					{
						if (end.Canceled)
						{
							state->Hits.clear();
							state->LastHits.clear();
							return;
						}

						Refresh(
							*state,
							Rectangle::FromPoints(end.Origin, end.Current)
						);
						if (state->Hits != state->LastHits)
						{
							Commit(*state);
						}
					},
				}
			);
		};

		events.Add(mocca::on(mocca::events::PointerMove, capture));
		events.Add(mocca::on(mocca::events::PointerUp, capture));

		return events;
	}

	auto Lasso::Rect() const -> Rectangle
	{
		if (_state == nullptr || !_state->Capture.Active())
		{
			return {};
		}

		const auto& capture = _state->Capture.State();
		return Rectangle::FromPoints(capture.Origin, capture.Current);
	}

	auto Lasso::Active() const -> bool
	{
		return _state != nullptr && _state->Capture.Active();
	}

	auto Lasso::Dragging() const -> bool
	{
		return _state != nullptr && _state->Capture.Dragging();
	}

	auto Lasso::Hits() const -> const std::vector<std::uint64_t>&
	{
		static const std::vector<std::uint64_t> Empty;
		return _state != nullptr ? _state->Hits : Empty;
	}

	auto Lasso::Operation() const -> LassoOperation
	{
		return _state != nullptr ? _state->Operation : LassoOperation::Replace;
	}

	void Lasso::Item(std::uint64_t id, NodeRef* ref, bool disabled)
	{
		if (_state == nullptr || id == 0)
		{
			return;
		}

		_state->Items.push_back({
			.Id = id,
			.Ref = ref,
			.Disabled = disabled,
		});
	}

	void Lasso::Cancel()
	{
		if (_state == nullptr || !_state->Capture.Active())
		{
			return;
		}

		auto* surface = _state->Container != nullptr
							? _state->Container->Surface()
							: _state->Surface;
		auto node =
			_state->Container != nullptr ? _state->Container->Id() : 0;

		_state->Capture.Cancel(
			surface,
			node,
			PointerCaptureHandlers{
				.OnEnd =
					[state = _state](const PointerCaptureEnd&) -> void
				{
					state->Hits.clear();
					state->LastHits.clear();
				},
			}
		);
	}

	void Lasso::Update(double dt)
	{
		if (_state == nullptr || dt <= 0.0)
		{
			return;
		}

		if (!_state->Capture.Active() || !_state->Capture.Dragging())
		{
			return;
		}

		const auto& capture = _state->Capture.State();
		AutoScroll(
			*_state,
			capture.Current,
			_state->ScrollSpeed * static_cast<float>(dt)
		);
		Refresh(
			*_state,
			Rectangle::FromPoints(capture.Origin, capture.Current)
		);
		if (_state->Hits != _state->LastHits)
		{
			Commit(*_state);
		}
	}

	void Lasso::Refresh(State& state, Rectangle box)
	{
		state.Hits.clear();
		if (box.IsEmpty())
		{
			return;
		}

		for (const auto& item : state.Items)
		{
			if (item.Disabled || item.Ref == nullptr)
			{
				continue;
			}

			if (item.Ref->Rect().Intersects(box))
			{
				state.Hits.push_back(item.Id);
			}
		}
	}

	void Lasso::Commit(State& state)
	{
		state.LastHits = state.Hits;
		if (!state.OnSelect)
		{
			return;
		}

		ChangeDetails details{
			.Reason = ChangeReason::Drag,
			.Source = ChangeSource::Pointer,
		};
		state.OnSelect(state.Hits, state.Operation, details);
	}

	void Lasso::AutoScroll(State& state, Vector2 point, float distance)
	{
		if (!state.AutoScroll || state.Container == nullptr || distance <= 0.0F)
		{
			return;
		}

		Rectangle box = state.Container->Rect();
		if (box.IsEmpty())
		{
			return;
		}

		Vector2 delta{};
		if (point.X < box.X + state.ScrollEdge)
		{
			delta.X = -distance;
		}
		else if (point.X > box.X + box.Width - state.ScrollEdge)
		{
			delta.X = distance;
		}

		if (point.Y < box.Y + state.ScrollEdge)
		{
			delta.Y = -distance;
		}
		else if (point.Y > box.Y + box.Height - state.ScrollEdge)
		{
			delta.Y = distance;
		}

		if (delta.X == 0.0F && delta.Y == 0.0F)
		{
			return;
		}

		ScrollBy(state.Container, delta);
	}

	auto Lasso::ScrollBy(NodeRef* container, Vector2 delta) -> bool
	{
		if (container == nullptr)
		{
			return false;
		}

		auto* surface = container->Surface();
		if (surface == nullptr)
		{
			return false;
		}

		auto* node = ::mocca::detail::Node::FindNodeById(
			surface->Tree(),
			container->Id()
		);
		auto* scrollable = ::mocca::detail::findScrollableAncestor(node);
		if (scrollable == nullptr)
		{
			return false;
		}

		Vector2 before = scrollable->ScrollOffset;
		scrollable->ScrollOffset.X += delta.X;
		scrollable->ScrollOffset.Y += delta.Y;
		::mocca::detail::reclampScrollOffsets(surface->Tree());

		if (scrollable->ScrollOffset == before)
		{
			return false;
		}

		surface->MarkDirty();
		surface->RequestRepaint();
		return true;
	}

	auto useLasso(LassoOptions options) -> Lasso
	{
		auto stateRef = mocca::useRef<std::shared_ptr<Lasso::State>>();
		if (stateRef.Current == nullptr)
		{
			stateRef.Current = std::make_shared<Lasso::State>();
		}

		auto state = stateRef.Current;
		state->Container = options.Container;
		state->Surface = mocca::useContext()->CurrentSurface();
		state->AutoScroll = options.AutoScroll;
		state->ScrollEdge = options.ScrollEdge;
		state->ScrollStep = options.ScrollStep;
		state->ScrollSpeed = options.ScrollSpeed;
		state->OnSelect = std::move(options.OnSelect);
		state->Items.clear();

		return Lasso{state};
	}
}
