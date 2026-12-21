#include "TestSupport.h"
#include "behaviors/Gesture.h"
#include "core/NodeRef.h"
#include "style/StyleBuilder.h"
#include <optional>

namespace mtest
{
	using mocca::BoxDescriptor;
	using mocca::Element;
	using mocca::InputBatch;
	using mocca::NodeRef;
	using mocca::PointerDevice;
	using mocca::PointerEvent;
	using namespace mocca::styles;

	class GestureTest : public SurfaceTest
	{
	public:
		explicit GestureTest(const char* id = "mocca.test.gesture")
			: SurfaceTest(id)
		{
		}
	};

	auto sendPointer(mocca::Surface& surface, PointerEvent ev) -> void
	{
		InputBatch batch;
		batch.Pointer.push_back(ev);
		surface.ProcessInput(batch);
	}

	auto pointer(
		PointerEvent::Type type,
		float x,
		float y,
		std::uint32_t id = 0,
		PointerDevice device = PointerDevice::Mouse
	) -> PointerEvent
	{
		PointerEvent ev{};
		ev.EventType = type;
		ev.X = x;
		ev.Y = y;
		ev.Button = 0;
		ev.PointerId = id;
		ev.Device = device;
		ev.IsPrimary = true;
		return ev;
	}

	struct PointerRoutingProbe
	{
		int Downs = 0;
		int Ups = 0;
		int Cancels = 0;
		std::uint32_t LastPointerId = 0;
		PointerDevice LastDevice = PointerDevice::Mouse;
	};
	PointerRoutingProbe routingProbe;

	auto routingComponent() -> Element
	{
		return mocca::box({
			.Style =
				{
					Width(px(60)),
					Height(px(60)),
					BackgroundColor(mocca::colors::Red),
				},
			.Events = {
				mocca::on(
					mocca::events::PointerDown,
					[](PointerEvent& ev) -> void
					{
						routingProbe.Downs++;
						routingProbe.LastPointerId = ev.PointerId;
						routingProbe.LastDevice = ev.Device;
					}
				),
				mocca::on(
					mocca::events::PointerUp,
					[](PointerEvent&) -> void { routingProbe.Ups++; }
				),
				mocca::on(
					mocca::events::PointerCancel,
					[](PointerEvent&) -> void { routingProbe.Cancels++; }
				),
			},
		});
	}

	TEST_F(GestureTest, PointerCancelRouting)
	{
		routingProbe = {};
		auto* s = AddSurface(
			{.Width = 80, .Height = 80, .Title = "pointer-cancel"},
			[]() -> Element { return routingComponent(); }
		);
		Tick();

		sendPointer(
			*s,
			pointer(
				PointerEvent::Type::Down,
				20.0F,
				20.0F,
				7,
				PointerDevice::Touch
			)
		);
		EXPECT_EQ(routingProbe.Downs, 1);
		EXPECT_EQ(routingProbe.LastPointerId, 7U);
		EXPECT_EQ(routingProbe.LastDevice, PointerDevice::Touch);

		sendPointer(
			*s,
			pointer(
				PointerEvent::Type::Cancel,
				20.0F,
				20.0F,
				7,
				PointerDevice::Touch
			)
		);
		EXPECT_EQ(routingProbe.Cancels, 1);
		EXPECT_EQ(routingProbe.Ups, 0);

		sendPointer(*s, pointer(PointerEvent::Type::Down, 20.0F, 20.0F));
		sendPointer(*s, pointer(PointerEvent::Type::Up, 20.0F, 20.0F));
		EXPECT_EQ(routingProbe.Downs, 2);
		EXPECT_EQ(routingProbe.Ups, 1);
	}

	struct TapProbe
	{
		NodeRef Box;
		int Taps = 0;
		int Doubles = 0;
		PointerEvent Last{};
	};
	TapProbe tapProbe;

	auto tapComponent() -> Element
	{
		mocca::behaviors::TapOptions opts;
		opts.Ref = &tapProbe.Box;
		opts.MaxDistance = 10.0F;
		opts.MaxDuration = 0.5F;
		opts.DoubleTapDelay = 0.25F;
		opts.OnTap = [](const PointerEvent& ev) -> void
		{
			tapProbe.Taps++;
			tapProbe.Last = ev;
		};
		opts.OnDoubleTap = [](const PointerEvent& ev) -> void
		{
			tapProbe.Doubles++;
			tapProbe.Last = ev;
		};
		auto events = mocca::behaviors::useTap(opts);
		return mocca::box({
			.Style =
				{
					Width(px(60)),
					Height(px(60)),
					BackgroundColor(mocca::colors::Red),
				},
			.Events = std::move(events),
			.Ref = &tapProbe.Box,
		});
	}

	TEST_F(GestureTest, TapSlopDoubleTap)
	{
		tapProbe = {};
		auto* s = AddSurface(
			{.Width = 100, .Height = 100, .Title = "tap"},
			[]() -> Element { return tapComponent(); }
		);
		Tick();

		sendPointer(*s, pointer(PointerEvent::Type::Down, 20.0F, 20.0F));
		sendPointer(*s, pointer(PointerEvent::Type::Move, 40.0F, 20.0F));
		sendPointer(*s, pointer(PointerEvent::Type::Up, 40.0F, 20.0F));
		EXPECT_EQ(tapProbe.Taps, 0);
		EXPECT_EQ(tapProbe.Doubles, 0);

		Tick(0.1F, 1);
		sendPointer(*s, pointer(PointerEvent::Type::Down, 20.0F, 20.0F));
		sendPointer(*s, pointer(PointerEvent::Type::Up, 20.0F, 20.0F));
		EXPECT_EQ(tapProbe.Taps, 0);
		Tick(0.3F, 1);
		EXPECT_EQ(tapProbe.Taps, 1);
		EXPECT_EQ(tapProbe.Doubles, 0);

		Tick(0.4F, 1);
		sendPointer(*s, pointer(PointerEvent::Type::Down, 20.0F, 20.0F));
		sendPointer(*s, pointer(PointerEvent::Type::Up, 20.0F, 20.0F));
		Tick(0.08F, 1);
		sendPointer(*s, pointer(PointerEvent::Type::Down, 22.0F, 20.0F));
		sendPointer(*s, pointer(PointerEvent::Type::Up, 22.0F, 20.0F));
		EXPECT_EQ(tapProbe.Doubles, 1);
		EXPECT_EQ(tapProbe.Taps, 1);
		Tick(0.4F, 1);
		EXPECT_EQ(tapProbe.Taps, 1);
	}

	struct LongPressProbe
	{
		NodeRef Box;
		int Presses = 0;
	};
	LongPressProbe longPressProbe;

	auto longPressComponent() -> Element
	{
		mocca::behaviors::LongPressOptions opts;
		opts.Ref = &longPressProbe.Box;
		opts.Duration = 0.4F;
		opts.MaxDistance = 8.0F;
		opts.OnLongPress = [](const PointerEvent&) -> void
		{ longPressProbe.Presses++; };
		auto events = mocca::behaviors::useLongPress(opts);
		return mocca::box(
			BoxDescriptor{
				.Style =
					{
						Width(px(60)),
						Height(px(60)),
						BackgroundColor(mocca::colors::Blue),
					},
				.Events = std::move(events),
				.Ref = &longPressProbe.Box,
			}
		);
	}

	TEST_F(GestureTest, LongPressTimingAndSlop)
	{
		longPressProbe = {};
		auto* s = AddSurface(
			{.Width = 100, .Height = 100, .Title = "longpress"},
			[]() -> Element { return longPressComponent(); }
		);
		Tick();

		sendPointer(*s, pointer(PointerEvent::Type::Down, 20.0F, 20.0F));
		Tick(0.2F, 1);
		EXPECT_EQ(longPressProbe.Presses, 0);
		Tick(0.25F, 1);
		EXPECT_EQ(longPressProbe.Presses, 1);
		sendPointer(*s, pointer(PointerEvent::Type::Up, 20.0F, 20.0F));

		sendPointer(*s, pointer(PointerEvent::Type::Down, 20.0F, 20.0F));
		sendPointer(*s, pointer(PointerEvent::Type::Move, 40.0F, 20.0F));
		Tick(0.5F, 1);
		EXPECT_EQ(longPressProbe.Presses, 1);
		sendPointer(*s, pointer(PointerEvent::Type::Up, 40.0F, 20.0F));
	}

	struct DragProbe
	{
		NodeRef Box;
		std::optional<mocca::anim::MotionValue<mocca::Vector2>> Offset;
		std::optional<mocca::anim::MotionValue<mocca::Vector2>> Velocity;
		std::optional<mocca::anim::MotionValue<bool>> Dragging;
		std::optional<std::function<void()>> Cancel;
		int Renders = 0;
		int Starts = 0;
		int Ends = 0;
		mocca::Vector2 EndOffset{};
		mocca::Vector2 EndVelocity{};
	};
	DragProbe dragProbe;

	auto makeDragOptions() -> mocca::behaviors::DragOptions
	{
		mocca::behaviors::DragOptions opts;
		opts.Ref = &dragProbe.Box;
		opts.Axis = mocca::behaviors::DragAxis::Both;
		opts.Threshold = 4.0F;
		opts.Momentum = false;
		opts.OnStart = []() -> void { dragProbe.Starts++; };
		opts.OnEnd = [](const mocca::Vector2& offset,
						const mocca::Vector2& velocity) -> void
		{
			dragProbe.Ends++;
			dragProbe.EndOffset = offset;
			dragProbe.EndVelocity = velocity;
		};
		return opts;
	}

	auto dragComponent() -> Element
	{
		dragProbe.Renders++;
		auto drag = mocca::behaviors::useDrag(makeDragOptions());
		dragProbe.Offset = drag.Offset;
		dragProbe.Velocity = drag.Velocity;
		dragProbe.Dragging = drag.Dragging;
		dragProbe.Cancel = drag.Cancel;
		return mocca::box({
			.Style =
				{
					Width(px(40)),
					Height(px(40)),
					BackgroundColor(mocca::colors::Red),
				},
			.Events = std::move(drag.Events),
			.Ref = &dragProbe.Box,
		});
	}

	TEST_F(GestureTest, DragTranslatesWithoutRender)
	{
		dragProbe = {};
		auto* s = AddSurface(
			{.Width = 200, .Height = 150, .Title = "drag"},
			[]() -> Element { return dragComponent(); }
		);
		Tick();
		ASSERT_TRUE(dragProbe.Box.Valid());
		ASSERT_TRUE(dragProbe.Offset.has_value());
		int renders = dragProbe.Renders;

		sendPointer(*s, pointer(PointerEvent::Type::Down, 20.0F, 20.0F));
		sendPointer(*s, pointer(PointerEvent::Type::Move, 23.0F, 20.0F));
		EXPECT_FALSE(dragProbe.Dragging->Get());
		Tick(0.016F, 1);
		int dragRenders = dragProbe.Renders;

		sendPointer(*s, pointer(PointerEvent::Type::Move, 60.0F, 50.0F));
		EXPECT_TRUE(dragProbe.Dragging->Get());
		EXPECT_EQ(dragProbe.Starts, 1);
		EXPECT_TRUE(dragProbe.Box.HasState("dragging"));
		EXPECT_NEAR(dragProbe.Offset->Get().X, 40.0F, 0.5F);
		EXPECT_NEAR(dragProbe.Offset->Get().Y, 30.0F, 0.5F);

		Tick(0.016F, 1);
		const auto* concat = firstConcat(commandsOf(*s));
		ASSERT_NE(concat, nullptr);
		EXPECT_NEAR(concat->Matrix.M[2], 40.0F, 0.5F);
		EXPECT_NEAR(concat->Matrix.M[5], 30.0F, 0.5F);
		EXPECT_EQ(dragProbe.Renders, dragRenders);

		sendPointer(*s, pointer(PointerEvent::Type::Up, 60.0F, 50.0F));
		Tick(0.016F, 1);
		EXPECT_FALSE(dragProbe.Dragging->Get());
		EXPECT_FALSE(dragProbe.Box.HasState("dragging"));
		EXPECT_EQ(dragProbe.Ends, 1);
		EXPECT_NEAR(dragProbe.EndOffset.X, 40.0F, 0.5F);
		EXPECT_NEAR(dragProbe.EndOffset.Y, 30.0F, 0.5F);
		EXPECT_EQ(dragProbe.Renders, dragRenders);
		(void)renders;
	}

	struct ConstraintProbe
	{
		NodeRef Box;
		std::optional<mocca::anim::MotionValue<mocca::Vector2>> Offset;
		std::optional<mocca::anim::MotionValue<mocca::Vector2>> Velocity;
		std::optional<mocca::anim::MotionValue<bool>> Dragging;
		mocca::behaviors::DragAxis Axis = mocca::behaviors::DragAxis::Both;
		mocca::Vector2 Min{};
		mocca::Vector2 Max{};
		float Elastic = 0.0F;
		bool Momentum = false;
	};
	ConstraintProbe constraintProbe;

	auto constraintComponent() -> Element
	{
		mocca::behaviors::DragOptions opts;
		opts.Ref = &constraintProbe.Box;
		opts.Axis = constraintProbe.Axis;
		opts.Min = constraintProbe.Min;
		opts.Max = constraintProbe.Max;
		opts.Elastic = constraintProbe.Elastic;
		opts.Momentum = constraintProbe.Momentum;
		auto drag = mocca::behaviors::useDrag(opts);
		constraintProbe.Offset = drag.Offset;
		constraintProbe.Velocity = drag.Velocity;
		constraintProbe.Dragging = drag.Dragging;
		return mocca::box({
			.Style =
				{
					Width(px(20)),
					Height(px(20)),
					BackgroundColor(mocca::colors::Red),
				},
			.Events = std::move(drag.Events),
			.Ref = &constraintProbe.Box,
		});
	}

	TEST_F(GestureTest, DragConstraintsElasticAndCancel)
	{
		constraintProbe = {};
		constraintProbe.Axis = mocca::behaviors::DragAxis::Horizontal;
		constraintProbe.Min = {.X = -30.0F, .Y = -1000.0F};
		constraintProbe.Max = {.X = 50.0F, .Y = 1000.0F};
		constraintProbe.Elastic = 0.5F;
		constraintProbe.Momentum = false;

		auto* s = AddSurface(
			{.Width = 200, .Height = 100, .Title = "drag-constraints"},
			[]() -> Element { return constraintComponent(); }
		);
		Tick();

		sendPointer(*s, pointer(PointerEvent::Type::Down, 10.0F, 10.0F));
		sendPointer(*s, pointer(PointerEvent::Type::Move, 110.0F, 40.0F));
		EXPECT_NEAR(constraintProbe.Offset->Get().X, 75.0F, 0.5F);
		EXPECT_NEAR(constraintProbe.Offset->Get().Y, 0.0F, 0.5F);

		Tick(0.1F, 1);
		sendPointer(*s, pointer(PointerEvent::Type::Up, 110.0F, 40.0F));
		Tick(0.016F, 120);
		EXPECT_NEAR(constraintProbe.Offset->Get().X, 50.0F, 0.5F);
		EXPECT_NEAR(constraintProbe.Offset->Get().Y, 0.0F, 0.5F);

		sendPointer(*s, pointer(PointerEvent::Type::Down, 55.0F, 10.0F));
		sendPointer(*s, pointer(PointerEvent::Type::Move, 25.0F, 10.0F));
		EXPECT_NEAR(constraintProbe.Offset->Get().X, 20.0F, 0.5F);
		sendPointer(*s, pointer(PointerEvent::Type::Cancel, 25.0F, 10.0F));
		Tick(0.016F, 120);
		EXPECT_NEAR(constraintProbe.Offset->Get().X, 50.0F, 0.5F);
	}

	TEST_F(GestureTest, DragMomentumCoasts)
	{
		constraintProbe = {};
		constraintProbe.Axis = mocca::behaviors::DragAxis::Both;
		constraintProbe.Min = {.X = -1000.0F, .Y = -1000.0F};
		constraintProbe.Max = {.X = 1000.0F, .Y = 1000.0F};
		constraintProbe.Elastic = 0.0F;
		constraintProbe.Momentum = true;

		auto* s = AddSurface(
			{.Width = 600, .Height = 100, .Title = "drag-momentum"},
			[]() -> Element { return constraintComponent(); }
		);
		Tick();

		sendPointer(*s, pointer(PointerEvent::Type::Down, 10.0F, 10.0F));
		Tick(0.02F, 1);
		sendPointer(*s, pointer(PointerEvent::Type::Move, 50.0F, 10.0F));
		sendPointer(*s, pointer(PointerEvent::Type::Up, 50.0F, 10.0F));

		float releaseOffset = constraintProbe.Offset->Get().X;
		EXPECT_NEAR(releaseOffset, 40.0F, 1.0F);

		Tick(0.016F, 5);
		EXPECT_GT(constraintProbe.Offset->Get().X, releaseOffset + 5.0F);

		Tick(0.016F, 240);
		float coasted = constraintProbe.Offset->Get().X;
		EXPECT_GT(coasted, releaseOffset + 50.0F);
		EXPECT_LT(coasted, 1000.0F);
		Tick(0.016F, 30);
		EXPECT_NEAR(constraintProbe.Offset->Get().X, coasted, 0.5F);
	}
}
