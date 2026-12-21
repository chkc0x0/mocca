#include "gfx/Path.h"
#include "gtest/gtest.h"
#include <string_view>

namespace mtest
{
	using mocca::gfx::FillType;
	using mocca::gfx::Path;
	using ParseError = mocca::gfx::Path::ParseError;
	using mocca::gfx::PathVerb;

	void expectPoint(
		const mocca::Vector2& point,
		float x,
		float y,
		float epsilon = 1.0e-3F
	)
	{
		EXPECT_NEAR(point.X, x, epsilon);
		EXPECT_NEAR(point.Y, y, epsilon);
	}

	TEST(PathTest, EqualityComparesFillAndSegments)
	{
		Path a;
		a.MoveTo(0, 0).LineTo(1, 1);

		Path b = a;
		EXPECT_TRUE(a == b);

		b.LineTo(2, 2);
		EXPECT_FALSE(a == b);

		b = a;
		b.Fill = FillType::EvenOdd;
		EXPECT_FALSE(a == b);
	}

	TEST(PathTest, TruncateDropsTailSegments)
	{
		Path path;
		path.MoveTo(0, 0).LineTo(1, 1).LineTo(2, 2);

		path.Truncate(2);
		ASSERT_EQ(path.Segments().size(), 2U);

		path.Truncate(10);
		EXPECT_EQ(path.Segments().size(), 2U);
	}

	TEST(PathTest, CurrentPointIsSubpathStartAfterClose)
	{
		Path path;
		path.MoveTo(5, 5).LineTo(15, 5).Close();

		expectPoint(path.CurrentPoint(), 5, 5);

		path.MoveTo(20, 20);
		expectPoint(path.CurrentPoint(), 20, 20);

		path.LineTo(30, 20).Close();
		path.LineTo(1, 2);
		expectPoint(path.Segments().back().P[0], 1, 2);
		expectPoint(path.CurrentPoint(), 1, 2);
	}

	TEST(PathDataTest, EmptyInputIsValidEmptyPath)
	{
		Path path;
		EXPECT_TRUE(Path::ParsePathData("", path).Ok);
		EXPECT_TRUE(Path::ParsePathData("  \t\r\n", path).Ok);
		EXPECT_TRUE(path.IsEmpty());
	}

	TEST(PathDataTest, ParsesAbsoluteCommands)
	{
		Path path;
		ASSERT_TRUE(Path::ParsePathData("M0 0 L10 0 L10 10 Z", path).Ok);

		auto segments = path.Segments();
		ASSERT_EQ(segments.size(), 4U);
		EXPECT_EQ(segments[0].Verb, PathVerb::Move);
		EXPECT_EQ(segments[1].Verb, PathVerb::Line);
		EXPECT_EQ(segments[2].Verb, PathVerb::Line);
		EXPECT_EQ(segments[3].Verb, PathVerb::Close);
		expectPoint(segments[1].P[0], 10, 0);
		expectPoint(segments[2].P[0], 10, 10);
		expectPoint(path.CurrentPoint(), 0, 0);

		auto bounds = path.Bounds();
		EXPECT_FLOAT_EQ(bounds.X, 0.0F);
		EXPECT_FLOAT_EQ(bounds.Y, 0.0F);
		EXPECT_FLOAT_EQ(bounds.Width, 10.0F);
		EXPECT_FLOAT_EQ(bounds.Height, 10.0F);
	}

	TEST(PathDataTest, MovetoRepeatsAsLineto)
	{
		Path path;
		ASSERT_TRUE(Path::ParsePathData("M0 0 10 0 10 10", path).Ok);

		auto segments = path.Segments();
		ASSERT_EQ(segments.size(), 3U);
		EXPECT_EQ(segments[0].Verb, PathVerb::Move);
		EXPECT_EQ(segments[1].Verb, PathVerb::Line);
		EXPECT_EQ(segments[2].Verb, PathVerb::Line);
		expectPoint(segments[2].P[0], 10, 10);
	}

	TEST(PathDataTest, ParsesRelativeCommands)
	{
		Path path;
		ASSERT_TRUE(Path::ParsePathData("m1 2 l3 4 h5 v6", path).Ok);

		auto segments = path.Segments();
		ASSERT_EQ(segments.size(), 4U);
		expectPoint(segments[0].P[0], 1, 2);
		expectPoint(segments[1].P[0], 4, 6);
		expectPoint(segments[2].P[0], 9, 6);
		expectPoint(segments[3].P[0], 9, 12);
		expectPoint(path.CurrentPoint(), 9, 12);
	}

	TEST(PathDataTest, CloseResetsCurrentPointForRelativeCommands)
	{
		Path path;
		ASSERT_TRUE(Path::ParsePathData("M5 5 l10 0 z l0 10", path).Ok);

		auto segments = path.Segments();
		ASSERT_EQ(segments.size(), 4U);
		EXPECT_EQ(segments[2].Verb, PathVerb::Close);
		expectPoint(segments[3].P[0], 5, 15);
		expectPoint(path.CurrentPoint(), 5, 15);
	}

	TEST(PathDataTest, ReflectsCubicControlPointForSmoothCurve)
	{
		Path path;
		ASSERT_TRUE(
			Path::ParsePathData("M0 0 C0 10 10 10 10 0 S20 -10 20 0", path).Ok
		);

		auto segments = path.Segments();
		ASSERT_EQ(segments.size(), 3U);
		EXPECT_EQ(segments[2].Verb, PathVerb::Cubic);
		expectPoint(segments[2].P[0], 10, -10);
		expectPoint(segments[2].P[1], 20, -10);
		expectPoint(segments[2].P[2], 20, 0);
	}

	TEST(PathDataTest, ReflectsQuadControlPointForSmoothCurve)
	{
		Path path;
		ASSERT_TRUE(Path::ParsePathData("M0 0 Q5 10 10 0 T20 0", path).Ok);

		auto segments = path.Segments();
		ASSERT_EQ(segments.size(), 3U);
		EXPECT_EQ(segments[2].Verb, PathVerb::Quad);
		expectPoint(segments[2].P[0], 15, -10);
		expectPoint(segments[2].P[1], 20, 0);
	}

	TEST(PathDataTest, ParsesArc)
	{
		Path path;
		ASSERT_TRUE(Path::ParsePathData("M0 0 A5 5 0 0 1 10 0", path).Ok);

		auto segments = path.Segments();
		ASSERT_GT(segments.size(), 1U);
		EXPECT_EQ(segments[0].Verb, PathVerb::Move);
		for (std::size_t i = 1; i < segments.size(); ++i)
		{
			EXPECT_EQ(segments[i].Verb, PathVerb::Cubic);
		}
		expectPoint(segments.back().P[2], 10, 0);
		expectPoint(path.CurrentPoint(), 10, 0);
	}

	TEST(PathDataTest, ParsesArcFlagsWithoutSeparators)
	{
		Path path;
		ASSERT_TRUE(Path::ParsePathData("M0 0a5 5 0 0110 0", path).Ok);
		expectPoint(path.CurrentPoint(), 10, 0);
	}

	TEST(PathDataTest, ParsesRelativeArc)
	{
		Path path;
		ASSERT_TRUE(Path::ParsePathData("M3 4a5 5 0 015 0", path).Ok);
		expectPoint(path.CurrentPoint(), 8, 4);
	}

	TEST(PathDataTest, ParsesExponentsAndAdjacentDecimals)
	{
		Path path;
		ASSERT_TRUE(Path::ParsePathData("M1e1 2E-1L3.5.5", path).Ok);

		auto segments = path.Segments();
		ASSERT_EQ(segments.size(), 2U);
		expectPoint(segments[0].P[0], 10, 0.2F);
		expectPoint(segments[1].P[0], 3.5F, 0.5F);
	}

	TEST(PathDataTest, ParsesMultipleSubpaths)
	{
		Path path;
		ASSERT_TRUE(Path::ParsePathData("M0 0h10v10z m5 5h2", path).Ok);

		auto last = path.Segments().back();
		EXPECT_EQ(last.Verb, PathVerb::Line);
		expectPoint(last.P[0], 7, 5);
	}

	TEST(PathDataTest, RejectsDataNotStartingWithMoveto)
	{
		Path path;
		auto error = Path::ParsePathData("L0 0", path);
		ASSERT_FALSE(error.Ok);
		EXPECT_EQ(error.Offset, 0U);
		EXPECT_TRUE(path.IsEmpty());
	}

	TEST(PathDataTest, RollsBackOnMalformedInput)
	{
		Path path;
		path.MoveTo(1, 1);

		auto error = Path::ParsePathData("M0 0 L10", path);
		ASSERT_FALSE(error.Ok);
		ASSERT_EQ(path.Segments().size(), 1U);
		expectPoint(path.Segments()[0].P[0], 1, 1);
	}

	TEST(PathDataTest, RejectsInvalidArcFlag)
	{
		Path path;
		auto error = Path::ParsePathData("M0 0 A5 5 0 2 1 10 0", path);
		ASSERT_FALSE(error.Ok);
		EXPECT_EQ(error.Offset, 12U);
		EXPECT_TRUE(path.IsEmpty());
	}

	TEST(PathDataTest, RejectsGarbage)
	{
		Path path;
		auto error = Path::ParsePathData("M0 0 X", path);
		ASSERT_FALSE(error.Ok);
		EXPECT_EQ(error.Offset, 5U);
		EXPECT_TRUE(path.IsEmpty());
	}

	TEST(PathDataTest, RejectsArgumentsAfterClose)
	{
		Path path;
		auto error = Path::ParsePathData("M0 0 Z 5 5", path);
		ASSERT_FALSE(error.Ok);
		EXPECT_EQ(error.Offset, 7U);
	}
}
