#include "TestSupport.h"
#include "core/Hooks.h"
#include "core/NodeRef.h"
#include "style/StyleBuilder.h"
#include <cmath>
#include <optional>
#include <vector>

namespace mtest
{
	using mocca::BoxDescriptor;
	using mocca::Color;
	using mocca::Element;
	using mocca::ElementKey;
	using mocca::TransitionComplete;
	using namespace mocca::styles;

	class FlipTest : public SurfaceTest
	{
	public:
		explicit FlipTest(const char* id = "mocca.test.flip") : SurfaceTest(id)
		{
		}
	};

	auto concatTranslations(const Commands& cmds) -> std::vector<mocca::Vector2>
	{
		std::vector<mocca::Vector2> out;
		for (const auto& c : cmds)
		{
			if (const auto* cc = std::get_if<mocca::gfx::cmds::ConcatCmd>(&c))
			{
				out.push_back({
					.X = cc->Matrix.M[2],
					.Y = cc->Matrix.M[5],
				});
			}
		}
		return out;
	}

	auto hasTranslation(
		const std::vector<mocca::Vector2>& list,
		float x,
		float y,
		float eps = 0.5F
	) -> bool
	{
		for (const auto& v : list)
		{
			if (std::abs(v.X - x) <= eps && std::abs(v.Y - y) <= eps)
			{
				return true;
			}
		}
		return false;
	}

	struct FlipListProbe
	{
		std::optional<mocca::StateSetter<bool>> SetSwapped;
	};
	FlipListProbe flipList;

	auto swapListComponent() -> Element
	{
		auto [swapped, setSwapped] = mocca::useState(false);
		if (!flipList.SetSwapped)
		{
			flipList.SetSwapped.emplace(setSwapped);
		}

		Element a = mocca::box({
			.Key = ElementKey("a"),
			.Style = {
				Width(px(60)),
				Height(px(20)),
				BackgroundColor(mocca::colors::Red),
			},
		});
		Element b = mocca::box({
			.Key = ElementKey("b"),
			.Style = {
				Width(px(60)),
				Height(px(20)),
				BackgroundColor(mocca::colors::Blue),
			},
		});

		return mocca::box({
			.Style =
				{
					Width(px(60)),
					Height(px(40)),
					FlexDirection(FlexDirections::Column),
					Transition(0.2F, mocca::anim::presets::cubic::Linear),
				},
			.Children = swapped ? std::vector<Element>{b, a}
								: std::vector<Element>{a, b},
		});
	}

	TEST_F(FlipTest, FlipListReorder)
	{
		flipList = {};
		auto* s = AddSurface(
			{.Width = 120, .Height = 80, .Title = "flip-reorder"},
			[]() -> Element { return swapListComponent(); }
		);

		Tick();
		EXPECT_TRUE(concatTranslations(commandsOf(*s)).empty());

		(*flipList.SetSwapped)(true);
		Tick(0.0F, 1);

		auto start = concatTranslations(commandsOf(*s));
		EXPECT_TRUE(hasTranslation(start, 0.0F, 20.0F));
		EXPECT_TRUE(hasTranslation(start, 0.0F, -20.0F));

		Tick(0.1F, 1);
		auto mid = concatTranslations(commandsOf(*s));
		EXPECT_TRUE(hasTranslation(mid, 0.0F, 10.0F));
		EXPECT_TRUE(hasTranslation(mid, 0.0F, -10.0F));

		Tick(0.15F, 1);
		EXPECT_TRUE(concatTranslations(commandsOf(*s)).empty());
	}

	struct FlexFlipProbe
	{
		std::optional<mocca::StateSetter<bool>> SetColumn;
	};
	FlexFlipProbe flexFlip;

	auto flexDirectionComponent() -> Element
	{
		auto [column, setColumn] = mocca::useState(false);
		if (!flexFlip.SetColumn)
		{
			flexFlip.SetColumn.emplace(setColumn);
		}

		return mocca::box({
			.Style =
				{
					Width(px(120)),
					Height(px(60)),
					FlexDirection(
						column ? FlexDirections::Column : FlexDirections::Row
					),
					Transition(
						StyleProperty::FlexDirection,
						0.2F,
						mocca::anim::presets::cubic::Linear
					),
				},
			.Children = {
				mocca::box({
					.Key = ElementKey("fx-a"),
					.Style =
						{
							Width(px(20)),
							Height(px(20)),
							BackgroundColor(mocca::colors::Red),
						},
				}),
				mocca::box({
					.Key = ElementKey("fx-b"),
					.Style = {
						Width(px(20)),
						Height(px(20)),
						BackgroundColor(mocca::colors::Blue),
					},
				}),
			},
		});
	}

	TEST_F(FlipTest, FlipOnFlexDirectionTransition)
	{
		flexFlip = {};
		auto* s = AddSurface(
			{.Width = 200, .Height = 120, .Title = "flip-flex"},
			[]() -> Element { return flexDirectionComponent(); }
		);

		Tick();
		EXPECT_TRUE(concatTranslations(commandsOf(*s)).empty());

		(*flexFlip.SetColumn)(true);
		Tick(0.0F, 1);

		auto start = concatTranslations(commandsOf(*s));
		EXPECT_TRUE(hasTranslation(start, 20.0F, -20.0F));
	}

	struct WidthReflowProbe
	{
		std::optional<mocca::StateSetter<bool>> SetWide;
		mocca::NodeRef Child;
	};
	WidthReflowProbe widthReflow;

	auto WidthTransitionComponent() -> Element
	{
		auto [wide, setWide] = mocca::useState(false);
		if (!widthReflow.SetWide)
		{
			widthReflow.SetWide.emplace(setWide);
		}

		return mocca::box({
			.Style =
				{
					Width(px(wide ? 100.0F : 40.0F)),
					Height(px(40)),
					FlexDirection(FlexDirections::Row),
					JustifyContent(Justification::FlexEnd),
					Transition(
						StyleProperty::Width,
						0.2F,
						mocca::anim::presets::cubic::Linear
					),
				},
			.Children = {
				mocca::box({
					.Key = ElementKey("wr-child"),
					.Style =
						{
							Width(px(20)),
							Height(px(20)),
							BackgroundColor(mocca::colors::Red),
						},
					.Ref = &widthReflow.Child,
				}),
			},
		});
	}

	TEST_F(FlipTest, NoFlipDuringWidthTransition)
	{
		widthReflow = {};
		auto* s = AddSurface(
			{.Width = 160, .Height = 80, .Title = "flip-width"},
			[]() -> Element { return WidthTransitionComponent(); }
		);

		Tick();
		ASSERT_TRUE(widthReflow.Child.Valid());
		EXPECT_NEAR(widthReflow.Child.LayoutRect().X, 20.0F, 0.5F);

		(*widthReflow.SetWide)(true);
		Tick(0.0F, 1);
		Tick(0.1F, 1);

		EXPECT_NEAR(widthReflow.Child.LayoutRect().X, 50.0F, 1.0F);
		EXPECT_TRUE(concatTranslations(commandsOf(*s)).empty());

		Tick(0.15F, 1);
		EXPECT_NEAR(widthReflow.Child.LayoutRect().X, 80.0F, 0.5F);
		EXPECT_TRUE(concatTranslations(commandsOf(*s)).empty());
	}

	struct ResizeFlipProbe
	{
		mocca::NodeRef Child;
	};
	ResizeFlipProbe resizeFlip;

	auto resizeComponent() -> Element
	{
		return mocca::box(
			BoxDescriptor{
				.Style =
					{
						Width(percent(100)),
						Height(px(50)),
						FlexDirection(FlexDirections::Row),
						JustifyContent(Justification::FlexEnd),
						Transition(0.2F, mocca::anim::presets::cubic::Linear),
					},
				.Children = {
					mocca::box(
						BoxDescriptor{
							.Key = ElementKey("rs-child"),
							.Style =
								{
									Width(px(20)),
									Height(px(20)),
									BackgroundColor(mocca::colors::Red),
								},
							.Ref = &resizeFlip.Child,
						}
					),
				},
			}
		);
	}

	TEST_F(FlipTest, NoFlipOnSurfaceResize)
	{
		resizeFlip = {};
		auto* s = AddSurface(
			{.Width = 100, .Height = 50, .Title = "flip-resize"},
			[]() -> Element { return resizeComponent(); }
		);

		Tick();
		ASSERT_TRUE(resizeFlip.Child.Valid());
		EXPECT_NEAR(resizeFlip.Child.LayoutRect().X, 80.0F, 0.5F);

		mtest::InputSequence{}.Resize(200.0F, 50.0F).Flush(*s);
		Tick(0.0F, 1);

		EXPECT_NEAR(resizeFlip.Child.LayoutRect().X, 180.0F, 0.5F);
		EXPECT_TRUE(concatTranslations(commandsOf(*s)).empty());

		Tick(0.2F, 1);
		EXPECT_TRUE(concatTranslations(commandsOf(*s)).empty());
	}

	struct ClickProbe
	{
		std::optional<mocca::StateSetter<bool>> setSwapped;
		int clicksA = 0;
		int clicksB = 0;
	};
	ClickProbe flipClicks;

	auto clickFlipComponent() -> Element
	{
		auto [swapped, setSwapped] = mocca::useState(false);
		if (!flipClicks.setSwapped)
		{
			flipClicks.setSwapped.emplace(setSwapped);
		}

		Element a = mocca::box({
			.Key = ElementKey("click-a"),
			.Style =
				{
					Width(px(80)),
					Height(px(40)),
					BackgroundColor(mocca::colors::Red),
				},
			.Events = {
				mocca::on(
					mocca::events::PointerDown,
					[](mocca::PointerEvent&) -> void { flipClicks.clicksA++; }
				),
			},
		});
		Element b = mocca::box({
			.Key = ElementKey("click-b"),
			.Style =
				{
					Width(px(80)),
					Height(px(40)),
					BackgroundColor(mocca::colors::Blue),
				},
			.Events = {
				mocca::on(
					mocca::events::PointerDown,
					[](mocca::PointerEvent&) -> void { flipClicks.clicksB++; }
				),
			},
		});

		return mocca::box({
			.Style =
				{
					Width(px(80)),
					Height(px(80)),
					FlexDirection(FlexDirections::Column),
					Transition(0.2F, mocca::anim::presets::cubic::Linear),
				},
			.Children = swapped ? std::vector<Element>{b, a}
								: std::vector<Element>{a, b},
		});
	}

	TEST_F(FlipTest, FlipHitTestFollowsOffset)
	{
		flipClicks = {};
		auto* s = AddSurface(
			{.Width = 120, .Height = 100, .Title = "flip-hit"},
			[]() -> Element { return clickFlipComponent(); }
		);

		Tick();
		(*flipClicks.setSwapped)(true);
		Tick(0.0F, 1);

		mtest::click(*s, 40.0F, 20.0F);
		EXPECT_EQ(flipClicks.clicksA, 1);
		EXPECT_EQ(flipClicks.clicksB, 0);

		mtest::click(*s, 40.0F, 60.0F);
		EXPECT_EQ(flipClicks.clicksA, 1);
		EXPECT_EQ(flipClicks.clicksB, 1);

		Tick(0.25F, 1);
		EXPECT_TRUE(concatTranslations(commandsOf(*s)).empty());

		mtest::click(*s, 40.0F, 20.0F);
		EXPECT_EQ(flipClicks.clicksA, 1);
		EXPECT_EQ(flipClicks.clicksB, 2);

		mtest::click(*s, 40.0F, 60.0F);
		EXPECT_EQ(flipClicks.clicksA, 2);
		EXPECT_EQ(flipClicks.clicksB, 2);
	}

	struct NoArmProbe
	{
		std::optional<mocca::StateSetter<bool>> SetSwapped;
		mocca::NodeRef Child;
	};
	NoArmProbe noArm;

	auto unarmedSwapComponent() -> Element
	{
		auto [swapped, setSwapped] = mocca::useState(false);
		if (!noArm.SetSwapped)
		{
			noArm.SetSwapped.emplace(setSwapped);
		}

		Element a = mocca::box({
			.Key = ElementKey("na-a"),
			.Style =
				{
					Width(px(40)),
					Height(px(20)),
					BackgroundColor(mocca::colors::Red),
				},
			.Ref = &noArm.Child,
		});
		Element b = mocca::box({
			.Key = ElementKey("na-b"),
			.Style = {
				Width(px(40)),
				Height(px(20)),
				BackgroundColor(mocca::colors::Blue),
			},
		});

		return mocca::box({
			.Style =
				{
					Width(px(40)),
					Height(px(40)),
					FlexDirection(FlexDirections::Column),
				},
			.Children = swapped ? std::vector<Element>{b, a}
								: std::vector<Element>{a, b},
		});
	}

	TEST_F(FlipTest, NoFlipWithoutTransitionSpec)
	{
		noArm = {};
		auto* s = AddSurface(
			{.Width = 100, .Height = 80, .Title = "flip-unarmed"},
			[]() -> Element { return unarmedSwapComponent(); }
		);

		Tick();
		ASSERT_TRUE(noArm.Child.Valid());
		EXPECT_NEAR(noArm.Child.LayoutRect().Y, 0.0F, 0.5F);

		(*noArm.SetSwapped)(true);
		Tick(0.0F, 1);

		EXPECT_NEAR(noArm.Child.LayoutRect().Y, 20.0F, 0.5F);
		EXPECT_TRUE(concatTranslations(commandsOf(*s)).empty());
	}

	struct SpringFlipProbe
	{
		std::optional<mocca::StateSetter<bool>> SetSwapped;
	};
	SpringFlipProbe springFlip;

	auto springFlipComponent() -> Element
	{
		auto [swapped, setSwapped] = mocca::useState(false);
		if (!springFlip.SetSwapped)
		{
			springFlip.SetSwapped.emplace(setSwapped);
		}

		Element a = mocca::box({
				.Key = ElementKey("sp-a"),
				.Style = {
					Width(px(40)),
					Height(px(20)),
					BackgroundColor(mocca::colors::Red),
				},
			}
		);
		Element b = mocca::box({
				.Key = ElementKey("sp-b"),
				.Style = {
					Width(px(40)),
					Height(px(20)),
					BackgroundColor(mocca::colors::Blue),
				},
			}
		);

		return mocca::box({
				.Style =
					{
						Width(px(40)),
						Height(px(40)),
						FlexDirection(FlexDirections::Column),
						Transition(
							0.2F,
							mocca::anim::spring(400.0F, 30.0F, 1.0F)
						),
					},
				.Children = swapped ? std::vector<Element>{b, a}
									: std::vector<Element>{a, b},
			}
		);
	}

	TEST_F(FlipTest, FlipSpringSettles)
	{
		springFlip = {};
		auto* s = AddSurface(
			{.Width = 100, .Height = 80, .Title = "flip-spring"},
			[]() -> Element { return springFlipComponent(); }
		);

		Tick();
		(*springFlip.SetSwapped)(true);
		Tick(0.0F, 1);
		EXPECT_FALSE(concatTranslations(commandsOf(*s)).empty());

		Tick(0.016F, 200);
		EXPECT_TRUE(concatTranslations(commandsOf(*s)).empty());
	}
}
