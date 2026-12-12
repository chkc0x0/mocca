#include "TestSupport.h"
#include "gfx/Canvas.h"
#include "gfx/Capabilities.h"
#include "gfx/Matrix.h"
#include "gfx/Path.h"
#include <cmath>
#include <set>

namespace mtest
{
	TEST(PaintTest, FillStrokeSetStyle)
	{
		auto fill = mocca::gfx::Paint::Fill(mocca::colors::Red);
		EXPECT_EQ(fill.Style, mocca::gfx::PaintStyle::Fill);
		EXPECT_EQ(fill.Color, mocca::colors::Red);

		auto stroke = mocca::gfx::Paint::Stroke(mocca::colors::Blue, 4.0F);
		EXPECT_EQ(stroke.Style, mocca::gfx::PaintStyle::Stroke);
		EXPECT_EQ(stroke.Color, mocca::colors::Blue);
		EXPECT_FLOAT_EQ(stroke.StrokeWidth, 4.0F);
	}

	TEST(PaintTest, CanvasPutsPaintOnCommand)
	{
		mocca::gfx::Canvas canvas;
		canvas.DrawRect(
			{.X = 0, .Y = 0, .Width = 10, .Height = 10},
			mocca::gfx::Paint::Fill(mocca::colors::Red)
		);
		canvas.DrawRRect(
			{.Rect = {.X = 0, .Y = 0, .Width = 10, .Height = 10}, .Radii = {}},
			mocca::gfx::Paint::Stroke(mocca::colors::Blue, 2.0F)
		);

		auto cmds = canvas.Commands();
		ASSERT_EQ(cmds.size(), 2U);

		const auto* rect = std::get_if<mocca::gfx::cmds::DrawRectCmd>(
			cmds.data()
		);
		ASSERT_NE(rect, nullptr);
		EXPECT_EQ(rect->Paint.Style, mocca::gfx::PaintStyle::Fill);

		const auto* rrect = std::get_if<mocca::gfx::cmds::DrawRRectCmd>(
			&cmds[1]
		);
		ASSERT_NE(rrect, nullptr);
		EXPECT_EQ(rrect->Paint.Style, mocca::gfx::PaintStyle::Stroke);
		EXPECT_FLOAT_EQ(rrect->Paint.StrokeWidth, 2.0F);
	}

	TEST(MatrixTest, ConcatRTL)
	{
		auto translate = mocca::gfx::Matrix::Translate(10.0F, 20.0F);
		auto scale = mocca::gfx::Matrix::Scale(2.0F, 3.0F);

		auto combined = mocca::gfx::Matrix::Concat(translate, scale);
		auto mapped = combined.MapPoint({.X = 1.0F, .Y = 1.0F});

		EXPECT_FLOAT_EQ(mapped.X, 12.0F);
		EXPECT_FLOAT_EQ(mapped.Y, 23.0F);
	}

	TEST(MatrixTest, InvertRoundTrips)
	{
		auto matrix = mocca::gfx::Matrix::Concat(
			mocca::gfx::Matrix::Translate(5.0F, -3.0F),
			mocca::gfx::Matrix::Rotate(30.0F)
		);

		auto inverse = matrix.Invert();
		ASSERT_TRUE(inverse.has_value());

		mocca::Vector2 point{.X = 7.0F, .Y = 11.0F};
		auto back = inverse->MapPoint(matrix.MapPoint(point));

		EXPECT_NEAR(back.X, point.X, 0.0001F);
		EXPECT_NEAR(back.Y, point.Y, 0.0001F);
	}

	TEST(MatrixTest, MapRectBoundsRotation)
	{
		auto rotated = mocca::gfx::Matrix::Rotate(45.0F);
		auto bounds = rotated.MapRect(
			{.X = 0.0F, .Y = 0.0F, .Width = 10.0F, .Height = 10.0F}
		);

		EXPECT_NEAR(bounds.Width, 10.0F * std::sqrt(2.0F), 0.001F);
		EXPECT_NEAR(bounds.Height, 10.0F * std::sqrt(2.0F), 0.001F);
	}

	TEST(MatrixTest, TranslateOnlyClassification)
	{
		EXPECT_TRUE(mocca::gfx::Matrix::Identity().IsIdentity());
		EXPECT_TRUE(
			mocca::gfx::Matrix::Translate(3.0F, 4.0F).IsTranslateOnly()
		);
		EXPECT_FALSE(mocca::gfx::Matrix::Scale(2.0F, 2.0F).IsTranslateOnly());
	}

	TEST(GeometryTest, InsetRRectShrinks)
	{
		mocca::RRect outer{
			.Rect = {.X = 0, .Y = 0, .Width = 100, .Height = 50},
			.Radii = {
				.TopLeft = 10,
				.TopRight = 10,
				.BottomRight = 10,
				.BottomLeft = 10,
			},
		};
		mocca::EdgeSizes border{
			.Top = 5,
			.Right = 5,
			.Bottom = 5,
			.Left = 5,
		};

		auto inner = outer.Inset(border);

		EXPECT_FLOAT_EQ(inner.Rect.X, 5.0F);
		EXPECT_FLOAT_EQ(inner.Rect.Y, 5.0F);
		EXPECT_FLOAT_EQ(inner.Rect.Width, 90.0F);
		EXPECT_FLOAT_EQ(inner.Rect.Height, 40.0F);
		EXPECT_FLOAT_EQ(inner.Radii.TopLeft, 5.0F);
		EXPECT_FLOAT_EQ(inner.Radii.BottomRight, 5.0F);
	}

	TEST(GeometryTest, InsetRRectClampsRadii)
	{
		mocca::RRect outer{
			.Rect = {.X = 0, .Y = 0, .Width = 40, .Height = 40},
			.Radii = {
				.TopLeft = 4,
				.TopRight = 4,
				.BottomRight = 4,
				.BottomLeft = 4,
			},
		};
		mocca::EdgeSizes border{
			.Top = 8,
			.Right = 8,
			.Bottom = 8,
			.Left = 8,
		};

		auto inner = outer.Inset(border);

		EXPECT_FLOAT_EQ(inner.Radii.TopLeft, 0.0F);
		EXPECT_FLOAT_EQ(inner.Radii.TopRight, 0.0F);
		EXPECT_FLOAT_EQ(inner.Radii.BottomRight, 0.0F);
		EXPECT_FLOAT_EQ(inner.Radii.BottomLeft, 0.0F);
	}

	TEST(GeometryTest, EmptyRRectDetected)
	{
		EXPECT_TRUE(
			mocca::RRect(
				{.Rect = {.X = 0, .Y = 0, .Width = 0, .Height = 10},
				 .Radii = {}}
			).IsEmpty()
		);
		EXPECT_FALSE(
			mocca::RRect(
				{.Rect = {.X = 0, .Y = 0, .Width = 1, .Height = 10},
				 .Radii = {}}
			).IsEmpty()
		);
	}

	TEST(CanvasStateTest, SaveRestoreKeepsStreamBalanced)
	{
		mocca::gfx::Canvas canvas;
		canvas.Save();
		canvas.Translate(10.0F, 20.0F);
		canvas.Save();
		canvas.ClipRect({.X = 0, .Y = 0, .Width = 5, .Height = 5});
		canvas.Restore();
		canvas.Restore();

		auto cmds = canvas.Commands();
		EXPECT_EQ(saveCount(cmds), restoreCount(cmds));
		EXPECT_EQ(clipRectCount(cmds), 1);
		EXPECT_EQ(concatCount(cmds), 1);
	}

	TEST(CanvasStateTest, QuickRejectFollowsClipAndTransform)
	{
		mocca::gfx::Canvas canvas;
		canvas.ClipRect({.X = 0, .Y = 0, .Width = 10, .Height = 10});

		EXPECT_FALSE(
			canvas.QuickReject({.X = 0, .Y = 0, .Width = 5, .Height = 5})
		);

		canvas.Translate(100.0F, 0.0F);
		EXPECT_TRUE(
			canvas.QuickReject({.X = 0, .Y = 0, .Width = 5, .Height = 5})
		);
		EXPECT_FALSE(
			canvas.QuickReject({.X = -95.0F, .Y = 0, .Width = 5, .Height = 5})
		);
	}

	TEST(CanvasStateTest, QuickRejectConservativeOnRotation)
	{
		mocca::gfx::Canvas canvas;
		canvas.ClipRect({.X = 0, .Y = 0, .Width = 10, .Height = 10});
		canvas.Rotate(45.0F);

		EXPECT_FALSE(
			canvas.QuickReject({.X = 0, .Y = 0, .Width = 10, .Height = 10})
		);
		EXPECT_TRUE(
			canvas.QuickReject({.X = 100, .Y = 100, .Width = 10, .Height = 10})
		);
	}

	TEST(CanvasStateTest, AppendPreservesCommandStream)
	{
		mocca::gfx::Canvas child;
		child.Save();
		child.Translate(1.0F, 2.0F);
		child.Restore();

		mocca::gfx::Canvas parent;
		parent.Save();
		parent.Append(child);
		parent.Restore();

		auto cmds = parent.Commands();
		EXPECT_EQ(saveCount(cmds), restoreCount(cmds));
	}

	auto verbsOf(const mocca::gfx::Path& path)
		-> std::vector<mocca::gfx::PathVerb>
	{
		std::vector<mocca::gfx::PathVerb> verbs;
		for (const auto& point : path.Segments())
		{
			verbs.push_back(point.Verb);
		}
		return verbs;
	}

	auto countVerb(const mocca::gfx::Path& path, mocca::gfx::PathVerb verb)
		-> int
	{
		int n = 0;
		for (const auto& point : path.Segments())
		{
			n += point.Verb == verb ? 1 : 0;
		}
		return n;
	}

	TEST(PathTest, AddRectIsMoveLinesClose)
	{
		mocca::gfx::Path path;
		path.AddRect({.X = 1, .Y = 2, .Width = 10, .Height = 20});

		auto verbs = verbsOf(path);
		ASSERT_EQ(verbs.size(), 5U);
		EXPECT_EQ(verbs[0], mocca::gfx::PathVerb::Move);
		EXPECT_EQ(verbs[1], mocca::gfx::PathVerb::Line);
		EXPECT_EQ(verbs[2], mocca::gfx::PathVerb::Line);
		EXPECT_EQ(verbs[3], mocca::gfx::PathVerb::Line);
		EXPECT_EQ(verbs[4], mocca::gfx::PathVerb::Close);

		auto bounds = path.Bounds();
		EXPECT_FLOAT_EQ(bounds.X, 1.0F);
		EXPECT_FLOAT_EQ(bounds.Y, 2.0F);
		EXPECT_FLOAT_EQ(bounds.Width, 10.0F);
		EXPECT_FLOAT_EQ(bounds.Height, 20.0F);
	}

	TEST(PathTest, EmptyRectAddsNothing)
	{
		mocca::gfx::Path path;
		path.AddRect({.X = 0, .Y = 0, .Width = 0, .Height = 10});
		EXPECT_TRUE(path.IsEmpty());
	}

	TEST(PathTest, AddRRectUsesCubicsOnly)
	{
		mocca::gfx::Path path;
		path.AddRRect({
			.Rect = {.X = 0, .Y = 0, .Width = 40, .Height = 20},
			.Radii = {
				.TopLeft = 4,
				.TopRight = 4,
				.BottomRight = 4,
				.BottomLeft = 4,
			},
		});

		EXPECT_EQ(countVerb(path, mocca::gfx::PathVerb::Cubic), 4);
		EXPECT_EQ(countVerb(path, mocca::gfx::PathVerb::Move), 1);
		EXPECT_EQ(countVerb(path, mocca::gfx::PathVerb::Close), 1);

		auto bounds = path.Bounds();
		EXPECT_NEAR(bounds.X, 0.0F, 0.001F);
		EXPECT_NEAR(bounds.Y, 0.0F, 0.001F);
		EXPECT_NEAR(bounds.Width, 40.0F, 0.001F);
		EXPECT_NEAR(bounds.Height, 20.0F, 0.001F);
	}

	TEST(PathTest, AddRRectWithoutRadiiIsRect)
	{
		mocca::gfx::Path path;
		path.AddRRect({
			.Rect = {.X = 0, .Y = 0, .Width = 10, .Height = 10},
			.Radii = {},
		});

		EXPECT_EQ(countVerb(path, mocca::gfx::PathVerb::Cubic), 0);
		EXPECT_EQ(countVerb(path, mocca::gfx::PathVerb::Line), 3);
	}

	TEST(PathTest, AddRRectShrinksOverlappingRadii)
	{
		mocca::gfx::Path path;
		path.AddRRect({
			.Rect = {.X = 0, .Y = 0, .Width = 10, .Height = 10},
			.Radii = {
				.TopLeft = 10,
				.TopRight = 10,
				.BottomRight = 0,
				.BottomLeft = 0,
			},
		});

		auto bounds = path.Bounds();
		EXPECT_NEAR(bounds.Width, 10.0F, 0.001F);
		EXPECT_NEAR(bounds.Height, 10.0F, 0.001F);
	}

	TEST(PathTest, AddOvalIsFourCubicsInsideRect)
	{
		mocca::gfx::Path path;
		path.AddOval({.X = 5, .Y = 5, .Width = 20, .Height = 10});

		EXPECT_EQ(countVerb(path, mocca::gfx::PathVerb::Cubic), 4);
		EXPECT_EQ(countVerb(path, mocca::gfx::PathVerb::Move), 1);
		EXPECT_EQ(countVerb(path, mocca::gfx::PathVerb::Close), 1);

		auto bounds = path.Bounds();
		EXPECT_NEAR(bounds.X, 5.0F, 0.001F);
		EXPECT_NEAR(bounds.Y, 5.0F, 0.001F);
		EXPECT_NEAR(bounds.Width, 20.0F, 0.001F);
		EXPECT_NEAR(bounds.Height, 10.0F, 0.001F);
	}

	TEST(PathTest, ArcToQuarterCircleEndsOnRequestedPoint)
	{
		mocca::gfx::Path path;
		path.MoveTo(10.0F, 0.0F);
		path.ArcTo(10.0F, 10.0F, 0.0F, false, true, 0.0F, 10.0F);

		const auto& segments = path.Segments();
		ASSERT_GT(segments.size(), 1U);

		bool onlyCubics = true;
		for (size_t i = 1; i < segments.size(); i++)
		{
			onlyCubics = onlyCubics &&
						 segments[i].Verb == mocca::gfx::PathVerb::Cubic;
		}
		EXPECT_TRUE(onlyCubics);

		const auto& last = segments.back();
		EXPECT_NEAR(last.P[2].X, 0.0F, 0.01F);
		EXPECT_NEAR(last.P[2].Y, 10.0F, 0.01F);

		auto bounds = path.Bounds();
		EXPECT_NEAR(bounds.X, 0.0F, 0.01F);
		EXPECT_NEAR(bounds.Y, 0.0F, 0.01F);
		EXPECT_NEAR(bounds.Width, 10.0F, 0.01F);
		EXPECT_NEAR(bounds.Height, 10.0F, 0.01F);
	}

	TEST(PathTest, ArcToSplitsAt90Degrees)
	{
		mocca::gfx::Path path;
		path.MoveTo(10.0F, 0.0F);
		path.ArcTo(10.0F, 10.0F, 0.0F, false, true, -10.0F, 0.0F);

		EXPECT_EQ(countVerb(path, mocca::gfx::PathVerb::Cubic), 2);

		const auto& last = path.Segments().back();
		EXPECT_NEAR(last.P[2].X, -10.0F, 0.01F);
		EXPECT_NEAR(last.P[2].Y, 0.0F, 0.01F);
	}

	TEST(PathTest, ArcToScalesUpImpossibleRadii)
	{
		mocca::gfx::Path path;
		path.MoveTo(0.0F, 0.0F);
		path.ArcTo(1.0F, 1.0F, 0.0F, false, true, 20.0F, 0.0F);

		const auto& last = path.Segments().back();
		EXPECT_NEAR(last.P[2].X, 20.0F, 0.01F);
		EXPECT_NEAR(last.P[2].Y, 0.0F, 0.01F);
	}

	TEST(PathTest, ArcToZeroRadiusIsALine)
	{
		mocca::gfx::Path path;
		path.MoveTo(0.0F, 0.0F);
		path.ArcTo(0.0F, 5.0F, 0.0F, false, true, 10.0F, 10.0F);

		auto verbs = verbsOf(path);
		ASSERT_EQ(verbs.size(), 2U);
		EXPECT_EQ(verbs[1], mocca::gfx::PathVerb::Line);
	}

	TEST(PathTest, ArcToCoincidentEndpointsOmitted)
	{
		mocca::gfx::Path path;
		path.MoveTo(3.0F, 3.0F);
		path.ArcTo(5.0F, 5.0F, 0.0F, false, true, 3.0F, 3.0F);

		EXPECT_EQ(path.Segments().size(), 1U);
	}

	TEST(PathTest, ResetClearsPath)
	{
		mocca::gfx::Path path;
		path.AddRect({.X = 0, .Y = 0, .Width = 1, .Height = 1});
		path.Reset();

		EXPECT_TRUE(path.IsEmpty());
		EXPECT_TRUE(path.Bounds().IsEmpty());
	}

	TEST(CanvasPathTest, DrawCircleEmitsOvalCommand)
	{
		mocca::gfx::Canvas canvas;
		canvas.DrawCircle(
			10.0F,
			20.0F,
			5.0F,
			mocca::gfx::Paint::Fill(mocca::colors::Red)
		);

		auto cmds = canvas.Commands();
		ASSERT_EQ(cmds.size(), 1U);

		const auto* oval = std::get_if<mocca::gfx::cmds::DrawOvalCmd>(
			cmds.data()
		);
		ASSERT_NE(oval, nullptr);
		EXPECT_FLOAT_EQ(oval->Rect.X, 5.0F);
		EXPECT_FLOAT_EQ(oval->Rect.Y, 15.0F);
		EXPECT_FLOAT_EQ(oval->Rect.Width, 10.0F);
		EXPECT_FLOAT_EQ(oval->Rect.Height, 10.0F);
	}

	TEST(CanvasPathTest, DrawPathAndLineEmitCommands)
	{
		mocca::gfx::Canvas canvas;
		mocca::gfx::Path path;
		path.MoveTo(0.0F, 0.0F);
		path.LineTo(10.0F, 10.0F);
		path.Close();

		canvas.DrawPath(
			path,
			mocca::gfx::Paint::Stroke(mocca::colors::Blue, 2.0F)
		);
		canvas.DrawLine(
			0.0F,
			0.0F,
			4.0F,
			4.0F,
			mocca::gfx::Paint::Stroke(mocca::colors::Blue, 1.0F)
		);

		auto cmds = canvas.Commands();
		ASSERT_EQ(cmds.size(), 2U);

		const auto* drawn = std::get_if<mocca::gfx::cmds::DrawPathCmd>(
			cmds.data()
		);
		ASSERT_NE(drawn, nullptr);
		EXPECT_EQ(drawn->Geometry.Segments().size(), 3U);

		const auto* line = std::get_if<mocca::gfx::cmds::DrawLineCmd>(&cmds[1]);
		ASSERT_NE(line, nullptr);
		EXPECT_FLOAT_EQ(line->P1.Y, 4.0F);
	}

	TEST(CanvasPathTest, ClipPathNarrowsQuickReject)
	{
		mocca::gfx::Canvas canvas;
		mocca::gfx::Path clip;
		clip.AddRect({.X = 0, .Y = 0, .Width = 10, .Height = 10});
		canvas.ClipPath(clip);

		EXPECT_FALSE(
			canvas.QuickReject({.X = 0, .Y = 0, .Width = 5, .Height = 5})
		);
		EXPECT_TRUE(
			canvas.QuickReject({.X = 50, .Y = 50, .Width = 5, .Height = 5})
		);

		const auto* cmd = std::get_if<mocca::gfx::cmds::ClipPathCmd>(
			canvas.Commands().data()
		);
		ASSERT_NE(cmd, nullptr);
	}

	TEST(CapabilitiesTest, PathLikeCommandsMapToFeatures)
	{
		using mocca::gfx::bits;
		using mocca::gfx::Feature;

		mocca::gfx::Canvas canvas;
		mocca::gfx::Path path;
		path.AddRect({.X = 0, .Y = 0, .Width = 1, .Height = 1});

		canvas.DrawPath(path, mocca::gfx::Paint::Fill(mocca::colors::Red));
		canvas.DrawOval(
			{.X = 0, .Y = 0, .Width = 1, .Height = 1},
			mocca::gfx::Paint::Fill(mocca::colors::Red)
		);
		canvas.DrawLine(
			0.0F,
			0.0F,
			1.0F,
			1.0F,
			mocca::gfx::Paint::Fill(mocca::colors::Red)
		);
		canvas.ClipPath(path);

		auto cmds = canvas.Commands();

		EXPECT_EQ(
			mocca::gfx::drawCmdRequiredFeatures(cmds[0]),
			bits(Feature::Paths)
		);
		EXPECT_EQ(
			mocca::gfx::drawCmdRequiredFeatures(cmds[1]),
			bits(Feature::Ovals)
		);
		EXPECT_EQ(
			mocca::gfx::drawCmdRequiredFeatures(cmds[2]),
			bits(Feature::Lines) | bits(Feature::StrokedPaths)
		);
		EXPECT_EQ(
			mocca::gfx::drawCmdRequiredFeatures(cmds[3]),
			bits(Feature::ClipPath)
		);
	}

	TEST(CapabilitiesTest, StrokedPathAddsStrokeFeature)
	{
		mocca::gfx::Canvas canvas;
		mocca::gfx::Path path;
		path.AddRect({.X = 0, .Y = 0, .Width = 1, .Height = 1});
		canvas.DrawPath(
			path,
			mocca::gfx::Paint::Stroke(mocca::colors::Red, 2.0F)
		);

		using mocca::gfx::bits;
		using mocca::gfx::Feature;

		EXPECT_EQ(
			mocca::gfx::drawCmdRequiredFeatures(canvas.Commands().front()),
			bits(Feature::Paths) | bits(Feature::StrokedPaths)
		);
	}

	TEST(CapabilitiesTest, MissingFeaturesAreReported)
	{
		mocca::gfx::Canvas canvas;
		mocca::gfx::Path path;
		path.AddRect({.X = 0, .Y = 0, .Width = 1, .Height = 1});
		canvas.DrawPath(path, mocca::gfx::Paint::Fill(mocca::colors::Red));

		mocca::gfx::Capabilities caps{};
		EXPECT_EQ(
			mocca::gfx::drawCmdMissingFeatures(canvas.Commands(), caps),
			mocca::gfx::bits(mocca::gfx::Feature::Paths)
		);

		caps.Features = mocca::gfx::MinimumFeatures;
		EXPECT_EQ(
			mocca::gfx::drawCmdMissingFeatures(canvas.Commands(), caps),
			0U
		);
	}

	TEST(CapabilitiesTest, MinimumFeaturesCoverPaths)
	{
		using mocca::gfx::bits;
		using mocca::gfx::Feature;

		const auto Minimum = mocca::gfx::MinimumFeatures;
		EXPECT_NE(Minimum & bits(Feature::Paths), 0U);
		EXPECT_NE(Minimum & bits(Feature::StrokedPaths), 0U);
		EXPECT_NE(Minimum & bits(Feature::Ovals), 0U);
		EXPECT_NE(Minimum & bits(Feature::Lines), 0U);
		EXPECT_NE(Minimum & bits(Feature::RoundedRects), 0U);
	}
}
