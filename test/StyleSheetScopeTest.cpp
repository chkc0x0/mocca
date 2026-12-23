#include "TestSupport.h"
#include "core/Hooks.h"
#include "style/StyleEnums.h"

namespace mtest
{
	using namespace mocca;
	using namespace mocca::styles;

	using StyleSheetScopeTest = SurfaceTest;

	namespace
	{
		constexpr auto Scoped = mocca::Color(0x112233);

		auto fillCount(const Commands& cmds, mocca::Color color) -> int
		{
			int n = 0;
			for (const auto& cmd : cmds)
			{
				const auto* paint = paintOf(cmd);
				if (paint != nullptr && paint->Color == color)
				{
					++n;
				}
			}

			return n;
		}

		auto cells(std::uint32_t depth) -> SheetScope
		{
			return useStyleSheet(
				{
					{".cell", {BackgroundColor(Scoped)}},
				},
				deps(),
				{.Depth = depth}
			);
		}

		auto cell(ElementKey key) -> Element
		{
			return box(
				BoxDescriptor{
					.Key = key,
					.Style = {Width(px(20)), Height(px(20))},
					.Class = "cell",
				}
			);
		}
	}

	TEST_F(StyleSheetScopeTest, ReachesDownToDepthLimit)
	{
		auto* s = AddSurface(
			{.Width = 300, .Height = 200, .Title = "scope-depth"},
			[]() -> Element
			{
				return box(
					BoxDescriptor{
						.Style = {Width(px(300)), Height(px(200))},
						.Children =
							{
								box(BoxDescriptor{
									.Style = {Width(px(100)), Height(px(60))},
									.Children =
										{
											cell(ElementKey("l1")),
											box(BoxDescriptor{
												.Style =
													{
														Width(px(60)),
														Height(px(30)),
													},
												.Children =
													{
														cell(ElementKey("l2")),
														box(BoxDescriptor{
															.Style =
																{
																	Width(
																		px(30)
																	),
																	Height(
																		px(20)
																	),
																},
															.Children =
																{
																	cell(
																		ElementKey(
																			"l3"
																		)
																	),
																},
														}),
													},
											}),
										},
								}),
							},
						.Sheet = cells(3),
					}
				);
			}
		);

		Tick(2);

		EXPECT_EQ(fillCount(commandsOf(*s), Scoped), 2);
	}

	TEST_F(StyleSheetScopeTest, DoesNotLeakOutsideScope)
	{
		auto* s = AddSurface(
			{.Width = 300, .Height = 200, .Title = "scope-leak"},
			[]() -> Element
			{
				return box(
					BoxDescriptor{
						.Style =
							{
								FlexDirection(FlexDirections::Column),
								Width(px(300)),
								Height(px(200)),
							},
						.Children = {
							box(BoxDescriptor{
								.Style = {Width(px(100)), Height(px(50))},
								.Children = {cell(ElementKey("inside"))},
								.Sheet = cells(3),
							}),
							cell(ElementKey("outside")),
						},
					}
				);
			}
		);

		Tick(2);

		EXPECT_EQ(fillCount(commandsOf(*s), Scoped), 1);
	}

	TEST_F(StyleSheetScopeTest, PseudoElementSlotMatchesClass)
	{
		auto* s = AddSurface(
			{.Width = 300, .Height = 200, .Title = "scope-slot"},
			[]() -> Element
			{
				auto sheet = useStyleSheet(
					{
						// ok this looks bad...
						{
							.Selector = "::placeholder",
							.Declarations = {BackgroundColor(Scoped)},
						},
					},
					deps()
				);

				return box(
					BoxDescriptor{
						.Style = {Width(px(300)), Height(px(200))},
						.Children =
							{
								box(BoxDescriptor{
									.Style = {Width(px(20)), Height(px(20))},
									.Class = "::placeholder",
								}),
								box(BoxDescriptor{
									.Style = {Width(px(20)), Height(px(20))},
								}),
							},
						.Sheet = sheet,
					}
				);
			}
		);

		Tick(2);

		EXPECT_EQ(fillCount(commandsOf(*s), Scoped), 1);
	}

	TEST_F(StyleSheetScopeTest, ReachesPartsInScope)
	{
		auto* s = AddSurface(
			{.Width = 300, .Height = 200, .Title = "scope-parts"},
			[]() -> Element
			{
				auto sheet = useStyleSheet(
					{
						{
							.Selector = "::part(caret)",
							.Declarations = {BackgroundColor(Scoped)},
						},
					},
					deps()
				);

				return box(
					BoxDescriptor{
						.Style = {Width(px(300)), Height(px(200))},
						.Children =
							{
								text(
									TextDescriptor{
										.Content = "hi",
										.Parts =
											{
												partCaret(
													ElementKey("caret"),
													0,
													{Width(px(1))}
												),
											},
									}
								),
							},
						.Sheet = sheet,
					}
				);
			}
		);

		Tick(2);

		EXPECT_EQ(fillCount(commandsOf(*s), Scoped), 1);
	}

	TEST_F(StyleSheetScopeTest, PseudoElementSlotTakesStates)
	{
		auto* s = AddSurface(
			{.Width = 300, .Height = 200, .Title = "scope-slot-state"},
			[]() -> Element
			{
				auto sheet = useStyleSheet(
					{
						{
							.Selector = "::placeholder",
							.Declarations = {BackgroundColor(Scoped)},
						},
						{
							.Selector = "::placeholder:hover",
							.Declarations =
								{BackgroundColor(mocca::Color(0x778899))},
						},
					},
					deps()
				);

				return box(
					BoxDescriptor{
						.Style = {Width(px(300)), Height(px(200))},
						.Children =
							{
								box(BoxDescriptor{
									.Style = {Width(px(20)), Height(px(20))},
									.Id = "slot",
									.Class = "::placeholder",
								}),
							},
						.Sheet = sheet,
					}
				);
			}
		);

		Tick(2);

		EXPECT_EQ(fillCount(commandsOf(*s), Scoped), 1);

		s->GetElementById("slot").SetState(ElementState::Hovered);
		Tick(2);

		EXPECT_EQ(fillCount(commandsOf(*s), mocca::Color(0x778899)), 1);
	}

	TEST_F(StyleSheetScopeTest, NestedScopesStackAndOuterWins)
	{
		auto* s = AddSurface(
			{.Width = 300, .Height = 200, .Title = "scope-stack"},
			[]() -> Element
			{
				constexpr auto Outer = mocca::Color(0x112233);
				constexpr auto Inner = mocca::Color(0x445566);

				auto outer = useStyleSheet({
					{
						.Selector = "::part(caret)",
						.Declarations = {BackgroundColor(Outer)},
					},
					{
						.Selector = "::placeholder",
						.Declarations = {BackgroundColor(Outer)},
					},
				});
				auto inner = useStyleSheet({
					{
						.Selector = "::placeholder",
						.Declarations = {BackgroundColor(Inner)},
					},
				});

				return box(
					BoxDescriptor{
						.Style = {Width(px(300)), Height(px(200))},
						.Children =
							{
								box(BoxDescriptor{
									.Style = {Width(px(200)), Height(px(20))},
									.Class = "::placeholder",
									.Sheet = inner,
								}),
								text(
									TextDescriptor{
										.Content = "hi",
										.Parts =
											{
												partCaret(
													ElementKey("caret"),
													0,
													{Width(px(1))}
												),
											},
									}
								),
							},
						.Sheet = outer,
					}
				);
			}
		);

		Tick(2);

		EXPECT_EQ(fillCount(commandsOf(*s), mocca::Color(0x112233)), 2);
		EXPECT_EQ(fillCount(commandsOf(*s), mocca::Color(0x445566)), 0);
	}

	TEST_F(StyleSheetScopeTest, PseudoElementMustEndSelector)
	{
		EXPECT_FALSE(Selector("::placeholder .x").Valid());
		EXPECT_FALSE(Selector("::placeholder > .x").Valid());
		EXPECT_TRUE(Selector("::placeholder").Valid());
		EXPECT_TRUE(Selector(":hover").Valid());
		EXPECT_TRUE(Selector(".row ::placeholder").Valid());
		EXPECT_FALSE(Selector("::placeholder(x)").Valid());
	}
}
