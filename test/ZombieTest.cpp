#include "TestSupport.h"
#include "behaviors/Motion.h"
#include "core/async/AsyncHooks.h"
#include "core/Context.h"
#include "core/Hooks.h"
#include "core/Node.h"
#include "core/NodeRef.h"
#include "core/Surface.h"
#include <memory>
#include <vector>

namespace mtest
{
	using ZombieTest = SurfaceTest;

	using mocca::detail::Node;

	struct ListHarness
	{
		std::function<void(int)> SetCount;
		std::function<void(float)> SetHostTop;
		mocca::NodeRef* Row = nullptr;
		mocca::NodeRef* Host = nullptr;
	};

	auto rowElement(int index, mocca::NodeRef* ref) -> mocca::Element
	{
		return mocca::box(
			mocca::BoxDescriptor{
				.Key = static_cast<mocca::ElementKey>(index + 1),
				.Style =
					{
						mocca::styles::Width(mocca::styles::px(20.0F)),
						mocca::styles::Height(mocca::styles::px(10.0F)),
						mocca::styles::BackgroundColor(mocca::colors::Red),
					},
				.Ref = ref,
				.Id = index == 0 ? "row" : "",
				.Class = "card",
			}
		);
	}

	auto listSurface(
		SurfaceTest& t,
		const std::shared_ptr<ListHarness>& harness,
		int rows
	) -> mocca::Surface*
	{
		return t.AddSurface(
			{.Width = 200, .Height = 400, .Title = "zombies"},
			[harness, rows]() -> mocca::Element
			{
				auto [count, setCount] = mocca::useState(rows);
				auto [hostTop, setHostTop] = mocca::useState(0.0F);
				harness->SetCount = [setCount](int next) -> void
				{ setCount(next); };
				harness->SetHostTop = [setHostTop](float next) -> void
				{ setHostTop(next); };
				harness->Host = mocca::useNode();
				harness->Row = mocca::useNode();

				std::vector<mocca::Element> children;
				children.reserve(static_cast<std::size_t>(count));
				for (int i = 0; i < count; ++i)
				{
					children.push_back(
						rowElement(i, i == 0 ? harness->Row : nullptr)
					);
				}

				return mocca::box(
					mocca::BoxDescriptor{
						.Style =
							{
								mocca::styles::Width(mocca::styles::px(200.0F)),
								mocca::styles::Height(
									mocca::styles::px(400.0F)
								),
								mocca::styles::Margin(
									mocca::styles::px(hostTop)
								),
							},
						.Children = std::move(children),
						.Ref = harness->Host,
					}
				);
			}
		);
	}

	auto findNode(mocca::NodeRef* ref) -> Node*
	{
		if (ref == nullptr)
		{
			return nullptr;
		}

		return mocca::useContext()->FindNodeById(ref->Id());
	}

	TEST_F(ZombieTest, RemovalWithoutPresenceFree)
	{
		auto harness = std::make_shared<ListHarness>();
		auto* surface = listSurface(*this, harness, 8000);
		Tick();

		ASSERT_NE(surface, nullptr);
		ASSERT_EQ(surface->ZombieCount(), 0U);

		auto* row = findNode(harness->Row);
		ASSERT_NE(row, nullptr);
		auto rowId = row->Id;
		ASSERT_FALSE(row->SubtreeWantsZombie);

		harness->SetCount(0);
		Tick(3);

		EXPECT_EQ(surface->ZombieCount(), 0U);
		EXPECT_EQ(mocca::useContext()->FindNodeById(rowId), nullptr);
	}

	TEST_F(ZombieTest, IdleZombieDoesNotAnimate)
	{
		auto harness = std::make_shared<ListHarness>();
		auto* surface = listSurface(*this, harness, 3);
		Tick();

		auto* row = findNode(harness->Row);
		ASSERT_NE(row, nullptr);

		row->RequestZombie();
		row->AddZombieHold();

		harness->SetCount(0);
		Tick();

		ASSERT_EQ(surface->ZombieCount(), 1);
		EXPECT_EQ(row->ZombieHolds(), 1);

		auto paintsBefore = surface->PaintCount();
		Tick(60);

		EXPECT_EQ(surface->ZombieCount(), 1);
		EXPECT_FALSE(surface->IsAnimating());
		EXPECT_LE(surface->PaintCount() - paintsBefore, 1);
	}

	TEST_F(ZombieTest, ZombieDiesWhenHoldReleased)
	{
		auto harness = std::make_shared<ListHarness>();
		auto* surface = listSurface(*this, harness, 3);
		Tick();

		auto* row = findNode(harness->Row);
		ASSERT_NE(row, nullptr);
		auto rowId = row->Id;

		row->RequestZombie();
		row->AddZombieHold();
		harness->SetCount(0);
		Tick(2);

		ASSERT_EQ(surface->ZombieCount(), 1);
		EXPECT_NE(mocca::useContext()->FindNodeById(rowId), nullptr);

		row->ReleaseZombie();
		Tick(2);

		EXPECT_EQ(surface->ZombieCount(), 0);
		EXPECT_EQ(mocca::useContext()->FindNodeById(rowId), nullptr);
	}

	TEST_F(ZombieTest, ZombieWithoutHoldDiesImmediately)
	{
		auto harness = std::make_shared<ListHarness>();
		auto* surface = listSurface(*this, harness, 3);
		Tick();

		auto* row = findNode(harness->Row);
		ASSERT_NE(row, nullptr);
		auto rowId = row->Id;

		row->RequestZombie();
		harness->SetCount(0);
		Tick();

		EXPECT_EQ(surface->ZombieCount(), 0);
		EXPECT_EQ(mocca::useContext()->FindNodeById(rowId), nullptr);
	}

	TEST_F(ZombieTest, ZombieGhostNotHitTestable)
	{
		auto harness = std::make_shared<ListHarness>();
		auto* surface = listSurface(*this, harness, 3);
		Tick();

		auto* row = findNode(harness->Row);
		ASSERT_NE(row, nullptr);

		row->RequestZombie();
		row->AddZombieHold();
		harness->SetCount(0);
		Tick();

		ASSERT_EQ(surface->ZombieCount(), 1);

		auto bounds = row->SubtreeBounds;
		ASSERT_FALSE(bounds.IsEmpty());

		auto* hit = Node::HitTest(
			surface->Tree(),
			bounds.X + (bounds.Width * 0.5F),
			bounds.Y + (bounds.Height * 0.5F)
		);
		EXPECT_NE(hit, row);
	}

	TEST_F(ZombieTest, GhostFollowsParent)
	{
		auto harness = std::make_shared<ListHarness>();
		auto* surface = listSurface(*this, harness, 3);
		Tick();

		auto* row = findNode(harness->Row);
		auto* host = findNode(harness->Host);
		ASSERT_NE(row, nullptr);
		ASSERT_NE(host, nullptr);

		row->RequestZombie();
		row->AddZombieHold();
		harness->SetCount(0);
		Tick();

		ASSERT_EQ(surface->ZombieCount(), 1);

		auto offsetX = row->LayoutPos.X - host->LayoutPos.X;
		auto offsetY = row->LayoutPos.Y - host->LayoutPos.Y;
		auto hostY = host->LayoutPos.Y;

		harness->SetHostTop(60.0F);
		Tick(2);

		ASSERT_EQ(surface->ZombieCount(), 1);
		EXPECT_GT(host->LayoutPos.Y, hostY);
		EXPECT_FLOAT_EQ(row->LayoutPos.X, host->LayoutPos.X + offsetX);
		EXPECT_FLOAT_EQ(row->LayoutPos.Y, host->LayoutPos.Y + offsetY);
	}

	using namespace mocca::styles;

	auto addSheet(
		mocca::Surface* surface,
		std::string_view selector,
		mocca::styles::StyleList declarations
	) -> bool
	{
		mocca::styles::StyleSheet sheet;
		if (!sheet.Add(selector, std::move(declarations)))
		{
			return false;
		}

		surface->StyleSheets().Add(std::move(sheet));
		return true;
	}

	TEST_F(ZombieTest, ZombieRuleOptsIn)
	{
		auto harness = std::make_shared<ListHarness>();
		auto* surface = listSurface(*this, harness, 3);

		ASSERT_TRUE(addSheet(surface, ".card:zombie", {Opacity(0.0F)}));
		Tick();

		EXPECT_TRUE(surface->HasZombieRules());

		auto* row = findNode(harness->Row);
		ASSERT_NE(row, nullptr);
		EXPECT_FALSE(row->SubtreeWantsZombie);

		row->AddZombieHold();
		harness->SetCount(0);
		Tick();

		EXPECT_EQ(surface->ZombieCount(), 1);
		EXPECT_TRUE(row->HasState("zombie"));
	}

	TEST_F(ZombieTest, ZombieRuleWithoutExitPropertyDoesNotOptIn)
	{
		auto harness = std::make_shared<ListHarness>();
		auto* surface = listSurface(*this, harness, 3);

		ASSERT_TRUE(addSheet(
			surface,
			".card:zombie",
			{PointerEvents(PointerEventsType::None)}
		));
		Tick();

		EXPECT_FALSE(surface->HasZombieRules());

		auto* row = findNode(harness->Row);
		ASSERT_NE(row, nullptr);
		auto rowId = row->Id;
		row->AddZombieHold();
		harness->SetCount(0);
		Tick();

		EXPECT_EQ(surface->ZombieCount(), 0);
		EXPECT_EQ(mocca::useContext()->FindNodeById(rowId), nullptr);
	}

	TEST_F(ZombieTest, ZombieRuleOnAncestorDoesNotOptIn)
	{
		auto harness = std::make_shared<ListHarness>();
		auto* surface = listSurface(*this, harness, 3);

		ASSERT_TRUE(addSheet(surface, ".card:zombie .inner", {Opacity(0.0F)}));
		Tick();

		EXPECT_FALSE(surface->HasZombieRules());
	}

	struct CardHarness
	{
		std::function<void()> Remove;
		mocca::NodeRef* Card = nullptr;
		int Blurs = 0;
	};

	auto cardSurface(SurfaceTest& t, const std::shared_ptr<CardHarness>& h)
		-> mocca::Surface*
	{
		return t.AddSurface(
			{.Width = 100, .Height = 100, .Title = "focus"},
			[h]() -> mocca::Element
			{
				auto [present, setPresent] = mocca::useState(true);
				h->Remove = [setPresent]() -> void { setPresent(false); };
				h->Card = mocca::useNode();

				std::vector<mocca::Element> kids;
				if (present)
				{
					kids.push_back(
						mocca::box({
							.A11y = mocca::a11y(
								{.Role = mocca::aria::Role::Button}
							),
							.Style =
								{
									mocca::styles::Width(
										mocca::styles::px(20.0F)
									),
									mocca::styles::Height(
										mocca::styles::px(20.0F)
									),
								},
							.Events =
								{
									mocca::on(
										mocca::events::Blur,
										[h](mocca::FocusEvent&) -> void
										{ h->Blurs++; }
									),
								},
							.Ref = h->Card,
							.Focus = mocca::FocusMode::Tab,
							.Class = "card",
						})
					);
				}

				return mocca::box({
					.Style =
						{
							mocca::styles::Width(mocca::styles::px(100.0F)),
							mocca::styles::Height(mocca::styles::px(100.0F)),
						},
					.Children = std::move(kids),
				});
			}
		);
	}

	TEST_F(ZombieTest, FocusReleasedAtDetach)
	{
		auto harness = std::make_shared<CardHarness>();
		auto* surface = cardSurface(*this, harness);
		Tick();

		ASSERT_NE(harness->Card, nullptr);
		ASSERT_TRUE(harness->Card->Valid());
		auto cardId = harness->Card->Id();

		harness->Card->Focus();
		Tick();
		ASSERT_EQ(surface->GetFocusedNode(), cardId);

		auto* card = mocca::useContext()->FindNodeById(cardId);
		ASSERT_NE(card, nullptr);
		card->RequestZombie();
		card->AddZombieHold();

		harness->Remove();
		Tick();

		EXPECT_EQ(surface->GetFocusedNode(), 0);
		EXPECT_EQ(harness->Blurs, 1);

		Tick(3);
		EXPECT_EQ(surface->GetFocusedNode(), 0);
		EXPECT_EQ(harness->Blurs, 1);
	}

	TEST_F(ZombieTest, GhostNotInA11ySnapshot)
	{
		auto harness = std::make_shared<CardHarness>();
		auto* surface = cardSurface(*this, harness);
		Tick();

		ASSERT_NE(harness->Card, nullptr);
		auto cardId = harness->Card->Id();
		auto before = snapshotOf(*surface);
		ASSERT_TRUE(
			std::ranges::any_of(
				before->Nodes,
				[cardId](const auto& n) -> bool { return n.Id == cardId; }
			)
		);

		auto* card = mocca::useContext()->FindNodeById(cardId);
		ASSERT_NE(card, nullptr);
		card->RequestZombie();
		card->AddZombieHold();
		harness->Remove();
		Tick();

		ASSERT_EQ(surface->ZombieCount(), 1);

		auto after = snapshotOf(*surface);
		EXPECT_FALSE(
			std::ranges::any_of(
				after->Nodes,
				[cardId](const auto& n) -> bool { return n.Id == cardId; }
			)
		);
	}

	using namespace mocca::behaviors;

	struct PresenceHarness
	{
		std::function<void(bool)> SetOpen;
		std::function<void()> Drop;
		mocca::NodeRef* Row = nullptr;
		std::shared_ptr<bool> Open = std::make_shared<bool>(true);
		float Progress = 1.0F;
		bool SawExiting = false;
	};

	auto presenceSurface(
		SurfaceTest& t,
		const std::shared_ptr<PresenceHarness>& h,
		float exitDuration = 0.08F
	) -> mocca::Surface*
	{
		return t.AddSurface(
			{.Width = 100, .Height = 100, .Title = "presence"},
			[h, exitDuration]() -> mocca::Element
			{
				auto [shown, setShown] = mocca::useState(true);
				auto [tick, setTick] = mocca::useState(0);

				auto openFlag = h->Open;
				h->SetOpen = [openFlag, setTick, setShown](bool next) -> void
				{
					*openFlag = next;
					setShown(next);
					setTick(0);
				};
				h->Drop = [setShown]() -> void { setShown(false); };

				std::vector<mocca::Element> kids;
				if (shown)
				{
					kids.push_back(
						mocca::component(
							{[h, exitDuration]() -> mocca::Element
							 {
								 h->Row = mocca::useNode();
								 auto presence = usePresence({
									 .Present = *h->Open,
									 .ExitDuration = exitDuration,
								 });

								 h->Progress = presence.Progress();
								 h->SawExiting = h->SawExiting ||
												 presence.IsExiting();

								 return mocca::box({
									 .Style =
										 {
											 mocca::styles::Width(
												 mocca::styles::px(20.0F)
											 ),
											 mocca::styles::Height(
												 mocca::styles::px(10.0F)
											 ),
										 },
									 .Ref = h->Row,
									 .Class = "card",
								 });
							 }},
							1,
							"row"
						)
					);
				}

				return mocca::box({
					.Style =
						{
							mocca::styles::Width(mocca::styles::px(100.0F)),
							mocca::styles::Height(mocca::styles::px(100.0F)),
						},
					.Children = std::move(kids),
				});
			}
		);
	}

	TEST_F(ZombieTest, PresenceOptsSubtree)
	{
		auto harness = std::make_shared<PresenceHarness>();
		(void)presenceSurface(*this, harness);
		Tick();

		ASSERT_NE(harness->Row, nullptr);

		auto* box = mocca::useContext()->FindNodeById(harness->Row->Id());
		ASSERT_NE(box, nullptr);
		ASSERT_NE(box->Parent, nullptr);
		EXPECT_TRUE(box->Parent->IsComponent());
		EXPECT_TRUE(box->Parent->SubtreeWantsZombie);
		EXPECT_EQ(box->Parent->ZombieHolds(), 1);
	}

	TEST_F(ZombieTest, PresenceKeepsGhostUntilExit)
	{
		auto harness = std::make_shared<PresenceHarness>();
		auto* surface = presenceSurface(*this, harness);
		Tick();

		ASSERT_NE(harness->Row, nullptr);
		auto rowId = harness->Row->Id();

		harness->SetOpen(false);

		Tick();
		EXPECT_EQ(surface->ZombieCount(), 1);
		EXPECT_NE(mocca::useContext()->FindNodeById(rowId), nullptr);

		EXPECT_TRUE(RunUntil(
			[surface]() -> bool { return surface->ZombieCount() == 0; }
		));

		EXPECT_EQ(mocca::useContext()->FindNodeById(rowId), nullptr);
		EXPECT_TRUE(harness->SawExiting);
		EXPECT_LT(harness->Progress, 1.0F);
	}

	TEST_F(ZombieTest, ExitDeadlineRetiresLeakedHold)
	{
		auto harness = std::make_shared<PresenceHarness>();
		auto* surface = presenceSurface(*this, harness);
		Tick();

		ASSERT_NE(harness->Row, nullptr);
		auto rowId = harness->Row->Id();

		surface->SetZombieExitTimeoutMs(50.0);

		harness->Drop();
		Tick();

		ASSERT_NE(mocca::useContext()->FindNodeById(rowId), nullptr);

		EXPECT_TRUE(RunUntil(
			[surface]() -> bool { return surface->ZombieCount() == 0; }
		));
	}

	TEST_F(ZombieTest, ZombieRuleAnimatesGhostOut)
	{
		auto harness = std::make_shared<ListHarness>();
		auto* surface = listSurface(*this, harness, 3);

		ASSERT_TRUE(addSheet(surface, ".card", {Transition(0.10F)}));
		ASSERT_TRUE(addSheet(surface, ".card:zombie", {Opacity(0.0F)}));
		Tick();

		auto* row = findNode(harness->Row);
		ASSERT_NE(row, nullptr);
		auto rowId = row->Id;

		harness->SetCount(0);
		Tick();

		EXPECT_EQ(surface->ZombieCount(), 3);

		auto* ghost = mocca::useContext()->FindNodeById(rowId);
		ASSERT_NE(ghost, nullptr);
		float opacity =
			ghost->ResolveStyle().Get<mocca::styles::StyleProperty::Opacity>();
		EXPECT_LT(opacity, 1.0F);

		EXPECT_TRUE(RunUntil(
			[surface]() -> bool { return surface->ZombieCount() == 0; }
		));
	}

	TEST_F(ZombieTest, KeyedGhostRevivesWithSameNode)
	{
		auto harness = std::make_shared<PresenceHarness>();
		auto* surface = presenceSurface(*this, harness);
		Tick();

		ASSERT_NE(harness->Row, nullptr);
		const auto rowId = harness->Row->Id();
		auto* component = mocca::useContext()->FindNodeById(rowId);
		ASSERT_NE(component, nullptr);
		ASSERT_NE(component->Parent, nullptr);
		const auto compId = component->Parent->Id;
		const auto* host = component->Parent->Parent;
		ASSERT_NE(host, nullptr);

		harness->SetOpen(false);
		Tick();
		ASSERT_EQ(surface->ZombieCount(), 1);
		ASSERT_NE(mocca::useContext()->FindNodeById(compId), nullptr);

		harness->SetOpen(true);
		Tick();

		EXPECT_EQ(surface->ZombieCount(), 0);
		auto* revived = mocca::useContext()->FindNodeById(compId);
		ASSERT_NE(revived, nullptr);
		EXPECT_FALSE(revived->IsZombie());
		EXPECT_FALSE(revived->HasState("zombie"));
		EXPECT_EQ(revived->Parent, host);
	}

	TEST_F(ZombieTest, NodeRefControlsTheGhost)
	{
		auto harness = std::make_shared<ListHarness>();
		auto* surface = listSurface(*this, harness, 3);
		Tick();

		auto* row = findNode(harness->Row);
		ASSERT_NE(row, nullptr);
		auto rowId = row->Id;

		row->RequestZombie();
		row->AddZombieHold();
		harness->SetCount(0);
		Tick();

		ASSERT_EQ(surface->ZombieCount(), 1);
		EXPECT_TRUE(harness->Row->IsZombie());

		harness->Row->ReleaseZombie();
		Tick(2);

		EXPECT_EQ(surface->ZombieCount(), 0);
		EXPECT_EQ(mocca::useContext()->FindNodeById(rowId), nullptr);
		EXPECT_FALSE(harness->Row->IsZombie());
	}

	TEST_F(ZombieTest, ReducedMotion)
	{
		auto harness = std::make_shared<PresenceHarness>();
		auto* surface = presenceSurface(*this, harness);
		Tick();

		ASSERT_NE(harness->Row, nullptr);
		auto compId =
			mocca::useContext()->FindNodeById(harness->Row->Id())->Parent->Id;

		surface->SetZombieExitsEnabled(false);
		harness->SetOpen(false);
		Tick();

		EXPECT_EQ(surface->ZombieCount(), 0);
		EXPECT_EQ(mocca::useContext()->FindNodeById(compId), nullptr);
	}

	struct AsyncHarness
	{
		std::function<void(bool)> SetOpen;
		std::function<void()> Drop;
		mocca::NodeRef* Row = nullptr;
		std::shared_ptr<bool> Open = std::make_shared<bool>(true);
		int FactoryCalls = 0;
		int Cleanups = 0;
		mocca::Promise<int> Last;
	};

	auto asyncSurface(SurfaceTest& t, const std::shared_ptr<AsyncHarness>& h)
		-> mocca::Surface*
	{
		return t.AddSurface(
			{.Width = 100, .Height = 100, .Title = "async"},
			[h]() -> mocca::Element
			{
				auto [shown, setShown] = mocca::useState(true);
				auto openFlag = h->Open;
				h->SetOpen = [openFlag, setShown](bool next) -> void
				{
					*openFlag = next;
					setShown(next);
				};
				h->Drop = [setShown]() -> void { setShown(false); };

				std::vector<mocca::Element> kids;
				if (shown)
				{
					kids.push_back(
						mocca::component(
							{[h]() -> mocca::Element
							 {
								 h->Row = mocca::useNode();
								 auto presence = usePresence({
									 .Present = *h->Open,
									 .ExitDuration = 0.08F,
								 });

								 auto async = mocca::useAsync(
									 [h]() -> mocca::Promise<int>
									 {
										 h->FactoryCalls++;
										 auto promise =
											 mocca::Promise<int>::New(
												 [](auto,
													auto,
													const mocca::async::
														CancelToken&) -> void
												 {
													 /* */
												 }
											 );
										 h->Last = promise;
										 return promise;
									 }
								 );

								 mocca::useEffect(
									 [h]() -> mocca::CleanupFn
									 {
										 return [h]() -> void
										 { h->Cleanups++; };
									 },
									 mocca::deps()
								 );

								 (void)presence;
								 (void)async;

								 return mocca::box({
									 .Style =
										 {
											 mocca::styles::Width(
												 mocca::styles::px(20.0F)
											 ),
											 mocca::styles::Height(
												 mocca::styles::px(10.0F)
											 ),
										 },
									 .Ref = h->Row,
									 .Class = "card",
								 });
							 }},
							1,
							"row"
						)
					);
				}

				return mocca::box({
					.Style =
						{
							mocca::styles::Width(mocca::styles::px(100.0F)),
							mocca::styles::Height(mocca::styles::px(100.0F)),
						},
					.Children = std::move(kids),
				});
			}
		);
	}

	TEST_F(ZombieTest, AsyncCancelledAtDetach)
	{
		auto harness = std::make_shared<AsyncHarness>();
		auto* surface = asyncSurface(*this, harness);
		Tick();

		ASSERT_EQ(harness->FactoryCalls, 1);
		ASSERT_TRUE(harness->Last.Pending());

		harness->SetOpen(false);
		Tick();

		ASSERT_EQ(surface->ZombieCount(), 1);
		EXPECT_FALSE(harness->Last.Pending());
		EXPECT_EQ(harness->FactoryCalls, 1);
	}

	TEST_F(ZombieTest, EffectCleanupWaitsForRetire)
	{
		auto harness = std::make_shared<AsyncHarness>();
		auto* surface = asyncSurface(*this, harness);
		Tick();

		harness->SetOpen(false);
		Tick();

		ASSERT_EQ(surface->ZombieCount(), 1);
		EXPECT_EQ(harness->Cleanups, 0);

		EXPECT_TRUE(RunUntil(
			[surface]() -> bool { return surface->ZombieCount() == 0; }
		));
		EXPECT_EQ(harness->Cleanups, 1);
	}

	TEST_F(ZombieTest, RevivedComponentRestartsAsyncWork)
	{
		auto harness = std::make_shared<AsyncHarness>();
		auto* surface = asyncSurface(*this, harness);
		Tick();

		ASSERT_EQ(harness->FactoryCalls, 1);
		auto first = harness->Last;

		harness->SetOpen(false);
		Tick();
		ASSERT_EQ(surface->ZombieCount(), 1);

		harness->SetOpen(true);
		Tick();

		EXPECT_EQ(surface->ZombieCount(), 0);
		EXPECT_EQ(harness->FactoryCalls, 2);
		EXPECT_FALSE(first.Pending());
		EXPECT_TRUE(harness->Last.Pending());

		harness->SetOpen(false);
		Tick();
		EXPECT_TRUE(RunUntil(
			[surface]() -> bool { return surface->ZombieCount() == 0; }
		));
		Tick(2);
	}

	TEST_F(ZombieTest, ZombieSurvivesSurfaceTeardownCleanly)
	{
		auto harness = std::make_shared<ListHarness>();
		auto* surface = listSurface(*this, harness, 3);
		Tick();

		auto* row = findNode(harness->Row);
		ASSERT_NE(row, nullptr);
		auto rowId = row->Id;

		row->RequestZombie();
		row->AddZombieHold();
		harness->SetCount(0);
		Tick();

		ASSERT_EQ(surface->ZombieCount(), 1);

		surface->RequestClose();
		Tick(3);

		EXPECT_EQ(mocca::useContext()->FindNodeById(rowId), nullptr);
	}

	struct StaggerPresenceProbe
	{
		std::shared_ptr<bool> Open = std::make_shared<bool>(true);
		std::function<void()> Close;
		std::vector<float> Progress;
		std::vector<int> ExitOrder;
		int Exits = 0;
	};
	std::shared_ptr<StaggerPresenceProbe> staggerProbe;

	auto staggerPresenceSurface(SurfaceTest& t) -> mocca::Surface*
	{
		staggerProbe = std::make_shared<StaggerPresenceProbe>();
		auto probe = staggerProbe;
		return t.AddSurface(
			{.Width = 100, .Height = 100, .Title = "presence-stagger"},
			[probe]() -> mocca::Element
			{
				auto [shown, setShown] = mocca::useState(true);
				probe->Close = [setShown]() -> void { setShown(false); };

				std::vector<mocca::Element> kids;
				if (shown)
				{
					for (int i = 0; i < 2; ++i)
					{
						kids.push_back(
							mocca::component(
								{[probe, i]() -> mocca::Element
								 {
									 if (probe->Progress.size() < 2)
									 {
										 probe->Progress.resize(2, 1.0F);
									 }
									 auto presence = usePresence({
										 .Present = *probe->Open,
										 .ExitDuration = 0.10F,
										 .ExitCurve = mocca::anim::presets::
											 cubic::Linear,
										 .ExitDelay = 0.05F,
										 .ExitStagger = 0.10F,
										 .OnExitComplete = [probe, i]() -> void
										 {
											 probe->Exits++;
											 probe->ExitOrder.push_back(i);
										 },
									 });
									 probe->Progress[static_cast<std::size_t>(
										 i
									 )] = presence.Progress();
									 return mocca::box({
										 .Style = {
											 mocca::styles::Width(
												 mocca::styles::px(20.0F)
											 ),
											 mocca::styles::Height(
												 mocca::styles::px(10.0F)
											 ),
										 },
									 });
								 }},
								mocca::ElementKey(200 + i),
								"row"
							)
						);
					}
				}

				return mocca::box({
					.Style =
						{
							mocca::styles::Width(mocca::styles::px(100.0F)),
							mocca::styles::Height(mocca::styles::px(100.0F)),
						},
					.Children = std::move(kids),
				});
			}
		);
	}

	TEST_F(ZombieTest, PresenceExitStaggerAndComplete)
	{
		auto* surface = staggerPresenceSurface(*this);
		Tick();
		ASSERT_NE(staggerProbe, nullptr);
		ASSERT_EQ(staggerProbe->Progress.size(), 2U);
		EXPECT_FLOAT_EQ(staggerProbe->Progress[0], 1.0F);
		EXPECT_FLOAT_EQ(staggerProbe->Progress[1], 1.0F);

		*staggerProbe->Open = false;
		staggerProbe->Close();
		Tick();
		EXPECT_EQ(surface->ZombieCount(), 2);
		EXPECT_EQ(staggerProbe->Exits, 0);

		Tick(0.04F, 1);
		EXPECT_EQ(staggerProbe->Exits, 0);

		Tick(0.06F, 1);
		EXPECT_NEAR(staggerProbe->Progress[0], 0.5F, 0.15F);
		EXPECT_NEAR(staggerProbe->Progress[1], 1.0F, 0.01F);

		EXPECT_TRUE(RunUntil(
			[probe = staggerProbe]() -> bool { return probe->Exits >= 1; },
			60
		));
		EXPECT_EQ(staggerProbe->Exits, 1);
		EXPECT_EQ(staggerProbe->ExitOrder.size(), 1U);
		EXPECT_EQ(staggerProbe->ExitOrder[0], 0);

		EXPECT_TRUE(RunUntil(
			[surface]() -> bool { return surface->ZombieCount() == 0; },
			120
		));
		EXPECT_EQ(staggerProbe->Exits, 2);
		ASSERT_EQ(staggerProbe->ExitOrder.size(), 2U);
		EXPECT_EQ(staggerProbe->ExitOrder[0], 0);
		EXPECT_EQ(staggerProbe->ExitOrder[1], 1);
	}
}
