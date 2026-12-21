#pragma once
#include "anim/Value.h"
#include "core/NodeRef.h"
#include <functional>

namespace mocca::behaviors
{
	struct ScrollGestureOptions
	{
	public:
		NodeRef* Ref = nullptr;
		float Threshold = 8.0F;
		float Friction = 4.5F;
		float MinFlingSpeed = 20.0F;
		bool LockAxis = true;
		std::function<void()> OnScrollStart;
	};

	struct ScrollGestureResult
	{
	public:
		anim::MotionValue<bool> Dragging;
		EventView Events;
		std::function<void()> Cancel;
	};

	auto useScrollGesture(const ScrollGestureOptions& options = {})
		-> ScrollGestureResult;
}
