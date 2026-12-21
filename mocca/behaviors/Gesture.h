#pragma once
#include "anim/Value.h"
#include "core/NodeRef.h"
#include "input/InputTypes.h"
#include <cstdint>
#include <functional>
#include <vector>

namespace mocca::behaviors
{
	enum class DragAxis : std::uint8_t
	{
		Both,
		Horizontal,
		Vertical,
	};

	struct PointerSample
	{
	public:
		Vector2 Position{};
		double Time = 0.0;
	};

	class PointerTracker
	{
	public:
		void SetSlop(float slop);
		void Begin(const PointerEvent& ev, double time);
		void Move(const PointerEvent& ev, double time);
		auto End(const PointerEvent& ev, double time) -> Vector2;
		void Cancel();

		[[nodiscard]] auto Active() const -> bool;
		[[nodiscard]] auto Dragging() const -> bool;
		[[nodiscard]] auto PointerId() const -> std::uint32_t;
		[[nodiscard]] auto Start() const -> Vector2;
		[[nodiscard]] auto Current() const -> Vector2;
		[[nodiscard]] auto Delta() const -> Vector2;
		[[nodiscard]] auto Velocity() const -> Vector2;
		[[nodiscard]] auto Elapsed(double now) const -> double;

	private:
		auto _addSample(Vector2 position, double time) -> void;
		[[nodiscard]] auto _computeVelocity() const -> Vector2;

		bool _active = false;
		bool _dragging = false;
		std::uint32_t _pointerId = 0;
		float _slop = 0.0F;
		double _startTime = 0.0;
		Vector2 _start{};
		Vector2 _current{};
		std::vector<PointerSample> _samples;
	};

	struct PanOptions
	{
	public:
		NodeRef* Ref = nullptr;
		DragAxis Axis = DragAxis::Both;
		float Threshold = 0.0F;
		Vector2 Min{
			.X = -1e30F,
			.Y = -1e30F,
		};
		Vector2 Max{
			.X = 1e30F,
			.Y = 1e30F,
		};
		float Elastic = 0.0F;
		bool Momentum = true;
		float Friction = 5.0F;
		float MinFlingSpeed = 20.0F;
		bool ApplyTranslate = false;
		bool SetDraggingState = false;
		bool TouchOnly = false;
		bool LockAxis = false;
		bool CaptureOnDown = true;
		bool SpringBackOnCancel = true;
		bool StopOnDown = false;
		std::function<void()> OnStart;
		std::function<void(const Vector2& offset, const Vector2& delta)> OnMove;
		std::function<void(const Vector2& offset, const Vector2& delta)>
			OnOffset;
		std::function<void(const Vector2& offset, const Vector2& velocity)>
			OnEnd;
	};

	using DragOptions = PanOptions;

	struct PanResult
	{
	public:
		anim::MotionValue<Vector2> Offset;
		anim::MotionValue<Vector2> Velocity;
		anim::MotionValue<bool> Dragging;
		EventView Events;
		std::function<void()> Cancel;
	};

	using DragResult = PanResult;

	auto usePan(const PanOptions& options = {}) -> PanResult;
	auto useDrag(const DragOptions& options = {}) -> DragResult;

	struct TapOptions
	{
	public:
		NodeRef* Ref = nullptr;
		float MaxDistance = 10.0F;
		float MaxDuration = 0.5F;
		float DoubleTapDelay = 0.3F;
		std::function<void(const PointerEvent&)> OnTap;
		std::function<void(const PointerEvent&)> OnDoubleTap;
	};

	auto useTap(const TapOptions& options = {}) -> EventView;

	struct LongPressOptions
	{
	public:
		NodeRef* Ref = nullptr;
		float Duration = 0.5F;
		float MaxDistance = 10.0F;
		std::function<void(const PointerEvent&)> OnLongPress;
	};

	auto useLongPress(const LongPressOptions& options = {}) -> EventView;

	struct PinchOptions
	{
	public:
		NodeRef* Ref = nullptr;
		float Threshold = 0.0F;
		float MinScale = 0.0F;
		float MaxScale = 1.0e30F;
		float MinRotation = -1.0e30F;
		float MaxRotation = 1.0e30F;
		bool ApplyTransform = false;
		bool SetPinchingState = false;
		std::function<void(double scale, double rotation, Vector2 origin)>
			OnStart;
		std::function<void(double scale, double rotation, Vector2 origin)>
			OnMove;
		std::function<
			void(double scale, double rotation, Vector2 origin, bool canceled)>
			OnEnd;
	};

	using RotateOptions = PinchOptions;

	struct PinchResult
	{
	public:
		anim::MotionValue<double> Scale;
		anim::MotionValue<double> Rotation;
		anim::MotionValue<Vector2> Origin;
		anim::MotionValue<bool> Active;
		EventView Events;
		std::function<void()> Cancel;
	};

	using RotateResult = PinchResult;

	auto usePinch(const PinchOptions& options = {}) -> PinchResult;
	auto useRotate(const RotateOptions& options = {}) -> PinchResult;
	auto usePinchRotate(const PinchOptions& options = {}) -> PinchResult;
}
