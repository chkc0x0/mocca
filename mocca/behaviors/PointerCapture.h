#pragma once
#include "core/NodeRef.h"
#include "input/InputTypes.h"
#include "utils/Math.h"
#include <functional>

namespace mocca
{
	class Surface;
}

namespace mocca::behaviors
{
	struct PointerCaptureOptions
	{
		float Threshold = 0.0F;
	};

	struct PointerCaptureStart
	{
		Vector2 Origin;
		Vector2 Current;
		PointerEvent Event;
	};

	struct PointerCaptureMove
	{
		Vector2 Origin;
		Vector2 Current;
		Vector2 Delta;
		bool Dragging = false;
		PointerEvent Event;
	};

	struct PointerCaptureEnd
	{
		Vector2 Origin;
		Vector2 Current;
		bool Canceled = false;
		PointerEvent Event;
	};

	struct PointerCaptureHandlers
	{
		std::function<void(const PointerCaptureStart&)> OnStart;
		std::function<void(const PointerCaptureMove&)> OnMove;
		std::function<void(const PointerCaptureEnd&)> OnEnd;
	};

	struct PointerCaptureState
	{
		bool Active = false;
		bool Dragging = false;
		std::uint32_t PointerId = 0;
		Vector2 Origin{};
		Vector2 Current{};
		float Threshold = 0.0F;
	};

	class PointerCapture
	{
	public:
		PointerCapture() = default;

		[[nodiscard]] auto State() const -> const PointerCaptureState&
		{
			return _state;
		}

		[[nodiscard]] auto Active() const -> bool
		{
			return _state.Active;
		}

		[[nodiscard]] auto Dragging() const -> bool
		{
			return _state.Dragging;
		}

		auto Begin(
			Surface* surface,
			::mocca::detail::NodeId node,
			const PointerEvent& down,
			PointerCaptureOptions options = {}
		) -> bool;

		auto Handle(
			Surface* surface,
			::mocca::detail::NodeId node,
			PointerEvent& event,
			PointerCaptureHandlers handlers
		) -> bool;

		void Cancel(
			Surface* surface,
			::mocca::detail::NodeId node,
			PointerCaptureHandlers handlers
		);

		void Release(Surface* surface, ::mocca::detail::NodeId node);

	private:
		void _end(
			Surface* surface,
			::mocca::detail::NodeId node,
			bool canceled,
			const PointerEvent& event,
			PointerCaptureHandlers& handlers
		);

		PointerCaptureState _state;
		PointerCaptureOptions _options;
		bool _started = false;
	};
}
