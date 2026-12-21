#include "behaviors/PointerCapture.h"
#include "core/Surface.h"
#include <algorithm>

namespace mocca::behaviors
{
	auto PointerCapture::Begin(
		Surface* surface,
		detail::NodeId node,
		const PointerEvent& down,
		PointerCaptureOptions options
	) -> bool
	{
		if (surface == nullptr || node == 0)
		{
			return false;
		}

		if (down.EventType != PointerEvent::Type::Down || down.Button != 0)
		{
			return false;
		}

		_state = {
			.Active = true,
			.Dragging = false,
			.PointerId = down.PointerId,
			.Origin = {.X = down.X, .Y = down.Y},
			.Current = {.X = down.X, .Y = down.Y},
			.Threshold = std::max(options.Threshold, 0.0F),
		};
		_options = options;

		if (!surface->TryCapturePointer(node, down.PointerId))
		{
			_state = {};
			return false;
		}
		_started = false;

		return true;
	}

	auto PointerCapture::Handle(
		Surface* surface,
		detail::NodeId node,
		PointerEvent& event,
		PointerCaptureHandlers handlers
	) -> bool
	{
		if (!_state.Active)
		{
			return false;
		}

		if (event.PointerId != _state.PointerId)
		{
			return false;
		}

		if (handlers.OnStart && !_started)
		{
			_started = true;
			handlers.OnStart(
				PointerCaptureStart{
					.Origin = _state.Origin,
					.Current = _state.Current,
					.Event = event,
				}
			);
		}

		if (event.EventType == PointerEvent::Type::Move)
		{
			_state.Current = {.X = event.X, .Y = event.Y};

			if (!_state.Dragging &&
				_state.Origin.Distance(_state.Current) >= _state.Threshold)
			{
				_state.Dragging = true;
			}

			if (handlers.OnMove)
			{
				handlers.OnMove(
					PointerCaptureMove{
						.Origin = _state.Origin,
						.Current = _state.Current,
						.Delta =
							{
								.X = _state.Current.X - _state.Origin.X,
								.Y = _state.Current.Y - _state.Origin.Y,
							},
						.Dragging = _state.Dragging,
						.Event = event,
					}
				);
			}
			return true;
		}

		if (event.EventType == PointerEvent::Type::Up)
		{
			if (event.Button != 0)
			{
				return false;
			}

			_state.Current = {.X = event.X, .Y = event.Y};
			_end(surface, node, false, event, handlers);
			return true;
		}

		if (event.EventType == PointerEvent::Type::Cancel)
		{
			_state.Current = {.X = event.X, .Y = event.Y};
			_end(surface, node, true, event, handlers);
			return true;
		}

		return false;
	}

	void PointerCapture::Cancel(
		Surface* surface,
		detail::NodeId node,
		PointerCaptureHandlers handlers
	)
	{
		if (!_state.Active)
		{
			return;
		}

		PointerEvent synth{};
		synth.EventType = PointerEvent::Type::Up;
		synth.X = _state.Current.X;
		synth.Y = _state.Current.Y;
		_end(surface, node, true, synth, handlers);
	}

	void PointerCapture::Release(Surface* surface, detail::NodeId node)
	{
		std::uint32_t pointerId = _state.PointerId;
		if (surface != nullptr)
		{
			surface->ReleasePointer(pointerId);
		}
		_state = {};
		_started = false;
	}

	void PointerCapture::_end(
		Surface* surface,
		detail::NodeId node,
		bool canceled,
		const PointerEvent& event,
		PointerCaptureHandlers& handlers
	)
	{
		PointerCaptureState state = _state;

		if (surface != nullptr)
		{
			surface->ReleasePointer(state.PointerId);
		}
		_state = {};
		_started = false;

		if (handlers.OnEnd)
		{
			handlers.OnEnd(
				PointerCaptureEnd{
					.Origin = state.Origin,
					.Current = state.Current,
					.Canceled = canceled,
					.Event = event,
				}
			);
		}
	}
}
