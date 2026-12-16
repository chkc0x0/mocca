#include "TestSupport.h"
#include "core/Hooks.h"
#include "core/Node.h"
#include "core/NodeRef.h"
#include "core/Selector.h"
#include "widgets/Component.h"
#include "widgets/ComponentRegistry.h"
#include <optional>
#include <string>

namespace mtest
{
	using namespace mocca::styles;
	using namespace mocca::widgets;

	using ComponentRegistryTest = SurfaceTest;

	struct RegistryCardProps
	{
		mc_baseComponentProps;
		std::string Label = "card";
	};

	mc_defineComponent(RegistryCard, RegistryCardProps);

	auto RegistryCard_t::_render(const RegistryCardProps& props) const
		-> mocca::Element
	{
		return mocca::box(
			mocca::BoxDescriptor{
				.Style = {Width(px(40.0F)), Height(px(40.0F))},
				.Children = {mocca::text(props.Label)},
				.Id = "registry-card",
			}
		);
	}

	struct RegistryBadgeProps
	{
		mc_baseComponentProps;
		int Count = 0;
	};

	mc_defineComponent(RegistryBadge, RegistryBadgeProps);

	auto RegistryBadge_t::_render(const RegistryBadgeProps& props) const
		-> mocca::Element
	{
		return mocca::box(
			mocca::BoxDescriptor{
				.Style = {Width(px(10.0F)), Height(px(10.0F))},
				.Children = {mocca::text(std::to_string(props.Count))},
				.Id = "registry-badge",
			}
		);
	}

	struct LateProps
	{
		mc_baseComponentProps;
	};

	struct Late_t : mocca::widgets::Component<Late_t, LateProps>
	{
		using mocca::widgets::Component<Late_t, LateProps>::operator();

	private:
		friend struct mocca::widgets::Component<Late_t, LateProps>;

		[[nodiscard]] auto _render(const LateProps& /**/) const
			-> mocca::Element
		{
			return mocca::box(
				mocca::BoxDescriptor{
					.Style = {Width(px(12.0F)), Height(px(12.0F))},
					.Id = "late",
				}
			);
		}
	};

	struct RegistryGuard
	{
		RegistryGuard()
		{
			ComponentRegistry::Reset();
		}

		~RegistryGuard()
		{
			while (ComponentRegistry::Pop())
			{
			}
			ComponentRegistry::Reset();
		}
	};

	auto swappedRender(const RegistryCardProps& /* */) -> mocca::Element
	{
		return mocca::box(
			mocca::BoxDescriptor{
				.Style = {Width(px(50.0F)), Height(px(50.0F))},
				.Children = {mocca::text("swapped")},
				.Id = "swapped-card",
			}
		);
	}

	auto wideRender(const RegistryCardProps& /* */) -> mocca::Element
	{
		return mocca::box(
			mocca::BoxDescriptor{
				.Style = {Width(px(90.0F)), Height(px(90.0F))},
				.Id = "wide-card",
			}
		);
	}

	auto surfaceShowingCard(SurfaceTest& test) -> mocca::Surface*
	{
		return test.AddSurface(
			{.Width = 200, .Height = 200, .Title = "registry"},
			[]() -> mocca::Element
			{
				return mocca::box(
					mocca::BoxDescriptor{.Children = {RegistryCard({})}}
				);
			}
		);
	}

	TEST_F(ComponentRegistryTest, SpawnsOwnRenderUntilReplaced)
	{
		RegistryGuard guard;

		auto* s = AddSurface(
			{.Width = 200, .Height = 200, .Title = "registry-default"},
			[]() -> mocca::Element
			{
				return mocca::box(
					mocca::BoxDescriptor{
						.Children = {
							RegistryCard(RegistryCardProps{.Label = "hello"}),
						},
					}
				);
			}
		);

		ASSERT_NE(s, nullptr);
		Tick();

		auto card = s->GetElementById("registry-card");
		ASSERT_TRUE(card.Valid());
		EXPECT_FLOAT_EQ(card.Rect().Width, 40.0F);

		EXPECT_FALSE(ComponentRegistry::IsReplaced(RegistryCard));
		EXPECT_FALSE(ComponentRegistry::IsReplaced<RegistryCard_t>());

		auto renderer = ComponentRegistry::Renderer<RegistryCard_t>();
		ASSERT_TRUE(static_cast<bool>(renderer));
	}

	TEST_F(ComponentRegistryTest, ReplacementRerendersWithoutStateChange)
	{
		RegistryGuard guard;

		auto* s = surfaceShowingCard(*this);
		ASSERT_NE(s, nullptr);
		Tick();
		ASSERT_TRUE(s->GetElementById("registry-card").Valid());

		auto before = ComponentRegistry::Generation();

		ComponentRegistry::Replace(RegistryCard, swappedRender);

		EXPECT_GT(ComponentRegistry::Generation(), before);
		EXPECT_TRUE(ComponentRegistry::IsReplaced(RegistryCard));

		Tick(2);

		EXPECT_FALSE(s->GetElementById("registry-card").Valid());
		auto swapped = s->GetElementById("swapped-card");
		ASSERT_TRUE(swapped.Valid());
		EXPECT_FLOAT_EQ(swapped.Rect().Width, 50.0F);
	}

	TEST_F(ComponentRegistryTest, RestoreGoesBackToOwnRender)
	{
		RegistryGuard guard;

		auto* s = surfaceShowingCard(*this);
		ASSERT_NE(s, nullptr);
		Tick();

		ComponentRegistry::Replace(RegistryCard, swappedRender);
		Tick();
		ASSERT_TRUE(s->GetElementById("swapped-card").Valid());

		EXPECT_TRUE(ComponentRegistry::Restore(RegistryCard));
		Tick();

		EXPECT_TRUE(s->GetElementById("registry-card").Valid());
		EXPECT_FALSE(s->GetElementById("swapped-card").Valid());
		EXPECT_FALSE(ComponentRegistry::Restore(RegistryCard));
	}

	TEST_F(ComponentRegistryTest, LaterLayerWinsPopRevealsOneBelow)
	{
		RegistryGuard guard;

		auto* s = surfaceShowingCard(*this);
		ASSERT_NE(s, nullptr);
		Tick();

		ComponentRegistry::Replace(RegistryCard, swappedRender);
		Tick();
		ASSERT_TRUE(s->GetElementById("swapped-card").Valid());
		ASSERT_EQ(ComponentRegistry::Depth(), 1U);

		{
			ComponentRegistry::Scope layer;
			EXPECT_EQ(ComponentRegistry::Depth(), 2U);

			ComponentRegistry::Replace(RegistryCard, wideRender);
			Tick();

			EXPECT_FALSE(s->GetElementById("swapped-card").Valid());
			auto wide = s->GetElementById("wide-card");
			ASSERT_TRUE(wide.Valid());
			EXPECT_FLOAT_EQ(wide.Rect().Width, 90.0F);

			EXPECT_EQ(ComponentRegistry::Count(), 2U);
		}

		EXPECT_EQ(ComponentRegistry::Depth(), 1U);
		Tick();

		EXPECT_FALSE(s->GetElementById("wide-card").Valid());
		EXPECT_TRUE(s->GetElementById("swapped-card").Valid());
	}

	TEST_F(ComponentRegistryTest, NestedLayersUnwindOrder)
	{
		RegistryGuard guard;

		ComponentRegistry::Replace<RegistryCard_t>(swappedRender);
		{
			ComponentRegistry::Scope middle;
			ComponentRegistry::Replace<RegistryCard_t>(wideRender);

			{
				ComponentRegistry::Scope top;
				ComponentRegistry::Replace<RegistryCard_t>(
					[](const RegistryCardProps&) -> mocca::Element
					{ return mocca::box(mocca::BoxDescriptor{.Id = "top"}); }
				);

				EXPECT_EQ(ComponentRegistry::Depth(), 3U);
			}

			EXPECT_EQ(ComponentRegistry::Depth(), 2U);
			EXPECT_EQ(ComponentRegistry::Count(), 2U);
		}

		EXPECT_EQ(ComponentRegistry::Depth(), 1U);
		EXPECT_TRUE(ComponentRegistry::IsReplaced(RegistryCard));
		EXPECT_EQ(ComponentRegistry::Count(), 1U);
	}

	TEST_F(ComponentRegistryTest, PoppingTheBottomLayerRefused)
	{
		RegistryGuard guard;

		EXPECT_EQ(ComponentRegistry::Depth(), 1U);
		EXPECT_FALSE(ComponentRegistry::Pop());
		EXPECT_EQ(ComponentRegistry::Depth(), 1U);
	}

	TEST_F(ComponentRegistryTest, PropsIdClassReachComponent)
	{
		RegistryGuard guard;

		auto* s = AddSurface(
			{.Width = 200, .Height = 200, .Title = "registry-identifiers"},
			[]() -> mocca::Element
			{
				return mocca::box(
					mocca::BoxDescriptor{
						.Children = {
							RegistryCard(
								RegistryCardProps{
									.Id = "the-card",
									.Class = "elevated",
								}
							),
						},
					}
				);
			}
		);

		ASSERT_NE(s, nullptr);
		Tick();

		auto* node = mocca::detail::Node::FindById(s->Tree(), "the-card");
		ASSERT_NE(node, nullptr);
		EXPECT_TRUE(node->IsComponent());

		auto matched = s->QuerySelector(
			mocca::Selector("RegistryCard.elevated")
		);
		EXPECT_TRUE(matched.Valid());
		EXPECT_EQ(matched.ElementId(), "the-card");
	}

	TEST_F(ComponentRegistryTest, ComponentTypeChangeStillRemounts)
	{
		RegistryGuard guard;

		static std::optional<mocca::StateSetter<bool>> setBadge;
		setBadge.reset();

		auto* s = AddSurface(
			{.Width = 200, .Height = 200, .Title = "registry-remount"},
			[]() -> mocca::Element
			{
				auto [badge, set] = mocca::useState(false);
				setBadge.emplace(set);

				return mocca::box(
					mocca::BoxDescriptor{
						.Children = {
							badge
								? RegistryBadge(RegistryBadgeProps{.Count = 2})
								: RegistryCard({}),
						},
					}
				);
			}
		);

		ASSERT_NE(s, nullptr);
		Tick();

		auto card = s->GetElementById("registry-card");
		ASSERT_TRUE(card.Valid());
		auto cardId = card.Id();

		ASSERT_TRUE(setBadge.has_value());
		(*setBadge)(true);
		Tick();

		EXPECT_FALSE(s->GetElementById("registry-card").Valid());
		auto badgeNode = s->GetElementById("registry-badge");
		ASSERT_TRUE(badgeNode.Valid());
		EXPECT_NE(badgeNode.Id(), cardId);
		EXPECT_FALSE(Saw("props do not match"));
	}

	TEST_F(ComponentRegistryTest, ReplacementMustTakeComponentsProps)
	{
		static_assert(mocca::widgets::ComponentRenderFn<
					  mocca::Element (*)(const RegistryCardProps&),
					  RegistryCardProps>);
		static_assert(!mocca::widgets::ComponentRenderFn<
					  mocca::Element (*)(const RegistryBadgeProps&),
					  RegistryCardProps>);
		static_assert(mocca::widgets::ComponentType<RegistryCard_t>);
		static_assert(!mocca::widgets::ComponentType<RegistryCardProps>);

		static_assert(
			requires(mocca::Element (*fn)(const RegistryCardProps&)) {
				ComponentRegistry::Replace(RegistryCard, fn);
			},
			"own props must be accepted"
		);

		static_assert(
			requires {
				ComponentRegistry::Replace<RegistryCard_t>(
					[](const RegistryCardProps&) -> mocca::Element
					{ return {}; }
				);
			},
			"type based form has to accept matching lambda"
		);

		SUCCEED();
	}

	TEST_F(ComponentRegistryTest, HandRolledComponentReplaced)
	{
		RegistryGuard guard;

		auto* s = AddSurface(
			{.Width = 200, .Height = 200, .Title = "registry-hand-rolled"},
			[]() -> mocca::Element
			{
				static constexpr Late_t Local{};
				return mocca::box(mocca::BoxDescriptor{.Children = {Local()}});
			}
		);

		ASSERT_NE(s, nullptr);
		Tick();
		ASSERT_TRUE(s->GetElementById("late").Valid());

		ComponentRegistry::Replace(
			Late_t{},
			[](const LateProps&) -> mocca::Element
			{ return mocca::box(mocca::BoxDescriptor{.Id = "late-replaced"}); }
		);
		Tick();

		EXPECT_FALSE(s->GetElementById("late").Valid());
		EXPECT_TRUE(s->GetElementById("late-replaced").Valid());
	}
}
