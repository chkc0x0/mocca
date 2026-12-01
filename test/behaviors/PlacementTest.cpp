#include "gtest/gtest.h"
#include "behaviors/Placement.h"

namespace mtest
{
	using PlacementTest = ::testing::Test;
	using namespace mocca::behaviors;

	auto anchor(float x, float y, float w, float h) -> mocca::Rectangle
	{
		return {.X = x, .Y = y, .Width = w, .Height = h};
	}

	auto size(float w, float h) -> mocca::Rectangle
	{
		return {.X = 0, .Y = 0, .Width = w, .Height = h};
	}

	TEST_F(PlacementTest, BottomCenterDefault)
	{
		auto result = computePopupPlacement(
			anchor(100, 100, 40, 20),
			size(80, 50),
			size(400, 400)
		);

		EXPECT_EQ(result.Side, PopupSide::Bottom);
		EXPECT_FALSE(result.Flipped);
		EXPECT_FLOAT_EQ(result.Frame.X, 80.0F);
		EXPECT_FLOAT_EQ(result.Frame.Y, 120.0F);
		EXPECT_FLOAT_EQ(result.Frame.Width, 80.0F);
		EXPECT_FLOAT_EQ(result.Frame.Height, 50.0F);
	}

	TEST_F(PlacementTest, StartAndEndAlignment)
	{
		PopupPlacementOptions options{};
		options.Preferred = {
			.Side = PopupSide::Bottom,
			.Align = PopupAlign::Start,
		};

		auto start = computePopupPlacement(
			anchor(100, 100, 40, 20),
			size(80, 50),
			size(400, 400),
			options
		);
		EXPECT_FLOAT_EQ(start.Frame.X, 100.0F);

		options.Preferred.Align = PopupAlign::End;
		auto end = computePopupPlacement(
			anchor(100, 100, 40, 20),
			size(80, 50),
			size(400, 400),
			options
		);
		EXPECT_FLOAT_EQ(end.Frame.X, 60.0F);
	}

	TEST_F(PlacementTest, TopAndSidePlacements)
	{
		PopupPlacementOptions options{};
		options.Preferred = {
			.Side = PopupSide::Top,
			.Align = PopupAlign::Center,
		};

		auto top = computePopupPlacement(
			anchor(100, 100, 40, 20),
			size(80, 50),
			size(400, 400),
			options
		);
		EXPECT_EQ(top.Side, PopupSide::Top);
		EXPECT_FLOAT_EQ(top.Frame.Y, 50.0F);

		options.Preferred.Side = PopupSide::Right;
		auto right = computePopupPlacement(
			anchor(100, 100, 40, 20),
			size(80, 50),
			size(400, 400),
			options
		);
		EXPECT_EQ(right.Side, PopupSide::Right);
		EXPECT_FLOAT_EQ(right.Frame.X, 140.0F);
		EXPECT_FLOAT_EQ(right.Frame.Y, 85.0F);
	}

	TEST_F(PlacementTest, OffsetApplied)
	{
		PopupPlacementOptions options{};
		options.Offset = {.Main = 6.0F, .Cross = 4.0F};

		auto result = computePopupPlacement(
			anchor(100, 100, 40, 20),
			size(80, 50),
			size(400, 400),
			options
		);

		EXPECT_FLOAT_EQ(result.Frame.X, 84.0F);
		EXPECT_FLOAT_EQ(result.Frame.Y, 126.0F);
	}

	TEST_F(PlacementTest, FlipsWhenNoRoomBelow)
	{
		auto result = computePopupPlacement(
			anchor(100, 370, 40, 20),
			size(80, 60),
			size(400, 400)
		);

		EXPECT_TRUE(result.Flipped);
		EXPECT_EQ(result.Side, PopupSide::Top);
		EXPECT_FLOAT_EQ(result.Frame.Y, 310.0F);
	}

	TEST_F(PlacementTest, NoFlipWhenDisabled)
	{
		PopupPlacementOptions options{};
		options.Flip = false;

		auto result = computePopupPlacement(
			anchor(100, 370, 40, 20),
			size(80, 60),
			size(400, 400),
			options
		);

		EXPECT_FALSE(result.Flipped);
		EXPECT_EQ(result.Side, PopupSide::Bottom);
		EXPECT_TRUE(result.Clamped);
	}

	TEST_F(PlacementTest, ShiftsToStayInsideBounds)
	{
		auto result = computePopupPlacement(
			anchor(380, 100, 40, 20),
			size(80, 50),
			size(400, 400)
		);

		EXPECT_TRUE(result.Shifted);
		EXPECT_LE(result.Frame.X + result.Frame.Width, 400.0F);
		EXPECT_GE(result.Frame.X, 0.0F);
	}

	TEST_F(PlacementTest, ShiftDisabledAndClamps)
	{
		PopupPlacementOptions options{};
		options.Shift = false;

		auto result = computePopupPlacement(
			anchor(380, 100, 40, 20),
			size(80, 50),
			size(400, 400),
			options
		);

		EXPECT_TRUE(result.Clamped);
		EXPECT_GT(result.OverflowX, 0.0F);
		EXPECT_LE(result.Frame.X + result.Frame.Width, 400.0F);
	}

	TEST_F(PlacementTest, MaxSizeRespected)
	{
		PopupPlacementOptions options{};
		options.MaxWidth = 60.0F;
		options.MaxHeight = 30.0F;

		auto result = computePopupPlacement(
			anchor(100, 100, 40, 20),
			size(200, 200),
			size(400, 400),
			options
		);

		EXPECT_FLOAT_EQ(result.Frame.Width, 60.0F);
		EXPECT_FLOAT_EQ(result.Frame.Height, 30.0F);
	}

	TEST_F(PlacementTest, PaddingKeepsInsideInset)
	{
		PopupPlacementOptions options{};
		options.Padding = 10.0F;

		auto result = computePopupPlacement(
			anchor(0, 100, 40, 20),
			size(80, 50),
			size(400, 400),
			options
		);

		EXPECT_GE(result.Frame.X, 10.0F);
	}

	TEST_F(PlacementTest, OppositeSideHelper)
	{
		EXPECT_EQ(oppositeSide(PopupSide::Top), PopupSide::Bottom);
		EXPECT_EQ(oppositeSide(PopupSide::Bottom), PopupSide::Top);
		EXPECT_EQ(oppositeSide(PopupSide::Left), PopupSide::Right);
		EXPECT_EQ(oppositeSide(PopupSide::Right), PopupSide::Left);
		EXPECT_TRUE(isVerticalSide(PopupSide::Top));
		EXPECT_FALSE(isVerticalSide(PopupSide::Left));
	}
}
