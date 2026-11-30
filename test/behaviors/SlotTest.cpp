#include "../TestSupport.h"
#include "behaviors/Slot.h"
#include "core/Hooks.h"

namespace mtest
{
	using namespace mocca::behaviors;
	using SlotTest = SurfaceTest;

	TEST_F(SlotTest, InternsByName)
	{
		auto a = slot("listbox.option");
		auto b = slot("listbox.option");
		auto c = slot("listbox.trigger");
		EXPECT_EQ(a, b);
		EXPECT_NE(a, c);
		EXPECT_NE(a.Value, 0U);
	}

	TEST_F(SlotTest, RegisterAndFind)
	{
		SlotRegistry registry;
		mocca::NodeRef ref;
		(void)ref;

		SlotId id = slot("test.find");
		registry.Register(id, 42, nullptr, 7);

		auto* entry = registry.Find(id, 42);
		ASSERT_NE(entry, nullptr);
		EXPECT_EQ(entry->Item, 42U);
		EXPECT_EQ(entry->Owner, 7U);

		EXPECT_EQ(registry.Find(id, 99), nullptr);
	}

	TEST_F(SlotTest, ClearOwnerRemovesOnlyThatOwner)
	{
		SlotRegistry registry;
		SlotId id = slot("test.owner");

		registry.Register(id, 1, nullptr, 100);
		registry.Register(id, 2, nullptr, 100);
		registry.Register(id, 3, nullptr, 200);

		registry.ClearOwner(100);

		EXPECT_EQ(registry.Find(id, 1), nullptr);
		EXPECT_EQ(registry.Find(id, 2), nullptr);
		ASSERT_NE(registry.Find(id, 3), nullptr);
		EXPECT_EQ(registry.Count(), 1U);
	}

	TEST_F(SlotTest, AllReturnsGroupedEntries)
	{
		SlotRegistry registry;
		SlotId id = slot("test.all");
		SlotId other = slot("test.all.other");

		registry.Register(id, 1, nullptr, 1);
		registry.Register(id, 2, nullptr, 1);
		registry.Register(other, 3, nullptr, 1);

		auto entries = registry.All(id);
		EXPECT_EQ(entries.size(), 2U);
	}

	TEST_F(SlotTest, NodeRefRegistersNodeId)
	{
		SlotRegistry registry;
		mocca::NodeRef* ref = nullptr;

		(void)AddSurface(
			{.Width = 100, .Height = 100, .Title = "slot-node"},
			[&]() -> mocca::Element
			{
				ref = mocca::useNode();
				return mocca::box(
					mocca::BoxDescriptor{
						.Style =
							{
								mocca::styles::Width(mocca::styles::px(10)),
								mocca::styles::Height(mocca::styles::px(10)),
							},
						.Ref = ref,
					}
				);
			}
		);

		Tick();
		ASSERT_NE(ref, nullptr);

		SlotId id = slot("test.node");
		registry.Register(id, 1, ref, 0);

		const auto* entry = registry.Find(id, 1);
		ASSERT_NE(entry, nullptr);
		EXPECT_EQ(entry->Node, ref->Id());
		EXPECT_EQ(entry->Surface, ref->Surface());
	}
}
