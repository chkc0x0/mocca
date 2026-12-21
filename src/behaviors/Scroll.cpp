#include "behaviors/Scroll.h"
#include "behaviors/Gesture.h"
#include "core/Context.h"
#include "core/Node.h"
#include "input/Scroll.h"

namespace mocca::behaviors
{
	auto scrollByDelta(NodeRef* ref, Vector2 delta) -> void
	{
		if (ref == nullptr || !ref->Valid())
		{
			return;
		}

		auto* ctx = useContext();
		if (ctx == nullptr)
		{
			return;
		}

		auto* node = ctx->FindNodeById(ref->Id());
		if (node == nullptr || node->Surface == nullptr)
		{
			return;
		}

		Vector2 offset = node->ScrollOffset;
		::mocca::detail::applyScroll(
			node,
			node->Surface,
			{
				.X = offset.X - delta.X,
				.Y = offset.Y - delta.Y,
			},
			ScrollSource::Drag
		);
	}

	auto useScrollGesture(const ScrollGestureOptions& options)
		-> ScrollGestureResult
	{
		PanOptions pan;
		pan.Ref = options.Ref;
		pan.Threshold = options.Threshold;
		pan.TouchOnly = true;
		pan.LockAxis = options.LockAxis;
		pan.Momentum = true;
		pan.Friction = options.Friction;
		pan.MinFlingSpeed = options.MinFlingSpeed;
		pan.CaptureOnDown = false;
		pan.SpringBackOnCancel = false;
		pan.ApplyTranslate = false;
		pan.SetDraggingState = false;

		auto start = options.OnScrollStart;
		pan.OnStart = [start]() -> void
		{
			if (start)
			{
				start();
			}
		};

		auto* ref = options.Ref;
		pan.OnOffset = [ref](const Vector2&, const Vector2& delta) -> void
		{ scrollByDelta(ref, delta); };

		auto result = usePan(pan);

		return ScrollGestureResult{
			.Dragging = result.Dragging,
			.Events = std::move(result.Events),
			.Cancel = std::move(result.Cancel),
		};
	}
}
