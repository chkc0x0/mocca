#include "TestSupport.h"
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

		return mocca::useCtx()->FindNodeById(ref->Id());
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
		EXPECT_EQ(mocca::useCtx()->FindNodeById(rowId), nullptr);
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
		EXPECT_NE(mocca::useCtx()->FindNodeById(rowId), nullptr);

		row->ReleaseZombie();
		Tick(2);

		EXPECT_EQ(surface->ZombieCount(), 0);
		EXPECT_EQ(mocca::useCtx()->FindNodeById(rowId), nullptr);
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
		EXPECT_EQ(mocca::useCtx()->FindNodeById(rowId), nullptr);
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

		EXPECT_EQ(mocca::useCtx()->FindNodeById(rowId), nullptr);
	}
}
