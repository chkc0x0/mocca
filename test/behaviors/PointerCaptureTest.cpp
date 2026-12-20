#include "TestSupport.h"
#include "behaviors/PointerCapture.h"
#include "core/Hooks.h"
#include "core/NodeRef.h"

namespace mtest
{
	using namespace mocca::behaviors;
	using PointerCaptureTest = SurfaceTest;

	struct CaptureState
	{
		PointerCapture Capture;
		mocca::Surface* SurfacePtr = nullptr;
		mocca::detail::NodeId Node = 0;

		int Starts = 0;
		int Moves = 0;
		int Ends = 0;
		bool Dragging = false;
		bool Canceled = false;
		mocca::Vector2 Delta{};
	};

	auto handlersFor(CaptureState& st) -> PointerCaptureHandlers
	{
		return {
			.OnStart = [&st](const PointerCaptureStart&) { st.Starts++; },
			.OnMove = [&st](const PointerCaptureMove& m) -> void
			{
				st.Moves++;
				st.Dragging = m.Dragging;
				st.Delta = m.Delta;
			},
			.OnEnd = [&st](const PointerCaptureEnd& e) -> void
			{
				st.Ends++;
				st.Canceled = e.Canceled;
			},
		};
	}

	auto makeCaptureSurface(PointerCaptureTest& t, CaptureState& st)
		-> mocca::Surface*
	{
		return t.AddSurface(
			{.Width = 200, .Height = 200, .Title = "capture"},
			[&]() -> mocca::Element
			{
				auto* node = mocca::useNode();
				st.SurfacePtr = mocca::useContext()->CurrentSurface();

				return mocca::box(
					mocca::BoxDescriptor{
						.Style =
							{
								mocca::styles::Width(mocca::styles::px(100)),
								mocca::styles::Height(mocca::styles::px(100)),
							},
						.Events =
							{
								mocca::on(
									mocca::events::PointerDown,
									[&st, node](mocca::PointerEvent& ev) -> void
									{
										if (st.Capture.Begin(
												st.SurfacePtr,
												node->Id(),
												ev,
												{.Threshold = 4.0F}
											))
										{
											st.Node = node->Id();
										}
									}
								),
								mocca::on(
									mocca::events::PointerMove,
									[&st](mocca::PointerEvent& ev) -> void
									{
										st.Capture.Handle(
											st.SurfacePtr,
											st.Node,
											ev,
											handlersFor(st)
										);
									}
								),
								mocca::on(
									mocca::events::PointerUp,
									[&st](mocca::PointerEvent& ev) -> void
									{
										st.Capture.Handle(
											st.SurfacePtr,
											st.Node,
											ev,
											handlersFor(st)
										);
									}
								),
							},
						.Ref = node,
					}
				);
			}
		);
	}

	TEST_F(PointerCaptureTest, Threshold)
	{
		CaptureState st;
		auto* s = makeCaptureSurface(*this, st);
		Tick();
		ASSERT_NE(s, nullptr);

		InputSequence{}.Down(10.0F, 10.0F).Flush(*s);
		EXPECT_TRUE(st.Capture.Active());
		EXPECT_EQ(st.Starts, 0) << "start reports on the first handled event";

		InputSequence{}.Move(12.0F, 11.0F).Flush(*s);
		EXPECT_EQ(st.Starts, 1);
		EXPECT_FALSE(st.Dragging);

		InputSequence{}.Move(40.0F, 10.0F).Flush(*s);
		EXPECT_TRUE(st.Dragging);
		EXPECT_FLOAT_EQ(st.Delta.X, 30.0F);

		InputSequence{}.Up(40.0F, 10.0F).Flush(*s);
		EXPECT_EQ(st.Ends, 1);
		EXPECT_FALSE(st.Canceled);
		EXPECT_FALSE(st.Capture.Active());
	}

	TEST_F(PointerCaptureTest, EventsOutsideNode)
	{
		CaptureState st;
		auto* s = makeCaptureSurface(*this, st);
		Tick();
		ASSERT_NE(s, nullptr);

		InputSequence{}.Down(10.0F, 10.0F).Flush(*s);
		int movesBefore = st.Moves;

		InputSequence{}.Move(180.0F, 180.0F).Flush(*s);
		EXPECT_GT(st.Moves, movesBefore);

		InputSequence{}.Up(180.0F, 180.0F).Flush(*s);
		EXPECT_EQ(st.Ends, 1);
		EXPECT_EQ(s->GetCapturedNode(), 0U);
	}

	TEST_F(PointerCaptureTest, Cancel)
	{
		CaptureState st;
		auto* s = makeCaptureSurface(*this, st);
		Tick();
		ASSERT_NE(s, nullptr);

		InputSequence{}.Down(10.0F, 10.0F).Flush(*s);
		ASSERT_TRUE(st.Capture.Active());

		st.Capture.Cancel(st.SurfacePtr, st.Node, handlersFor(st));
		EXPECT_EQ(st.Ends, 1);
		EXPECT_TRUE(st.Canceled);
		EXPECT_FALSE(st.Capture.Active());
		EXPECT_EQ(s->GetCapturedNode(), 0U);
	}

	TEST_F(PointerCaptureTest, NonPrimaryButto)
	{
		CaptureState st;
		auto* s = makeCaptureSurface(*this, st);
		Tick();
		ASSERT_NE(s, nullptr);

		InputSequence{}.Down(10.0F, 10.0F, 1).Flush(*s);
		EXPECT_FALSE(st.Capture.Active());
		EXPECT_EQ(s->GetCapturedNode(), 0U);
	}
}
