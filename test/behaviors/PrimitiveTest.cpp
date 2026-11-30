#include "TestSupport.h"
#include "behaviors/Primitive.h"
#include "core/Hooks.h"

namespace mtest
{
	using namespace mocca::behaviors;
	using PrimitiveTest = SurfaceTest;

	struct Counter : Primitive
	{
		int Value = 0;
	};

	struct Probe
	{
		int Value = 0;
		int Renders = 0;
	};

	auto counterKey() -> PrimitiveKey<Counter>&
	{
		static PrimitiveKey<Counter> key{"test.counter"};
		return key;
	}

	auto probeKey() -> PrimitiveKey<Probe>&
	{
		static PrimitiveKey<Probe> key{"test.probe"};
		return key;
	}

	TEST_F(PrimitiveTest, InstanceStableAcrossRenders)
	{
		PrimitiveHandle<Counter> first;
		PrimitiveHandle<Counter> second;
		std::function<void()> rerender;
		int renders = 0;

		(void)AddSurface(
			{.Width = 100, .Height = 100, .Title = "primitive"},
			[&]() -> mocca::Element
			{
				auto [tick, setTick] = mocca::useState(0);
				rerender = [setTick, tick]() -> void { setTick(tick + 1); };

				auto handle = useProvidePrimitive(
					counterKey(),
					[]() -> std::shared_ptr<Counter>
					{ return std::make_shared<Counter>(); }
				);

				if (renders == 0)
				{
					first = std::move(handle);
				}
				else
				{
					second = std::move(handle);
				}
				renders++;

				return box(10, 10);
			}
		);

		Tick();
		rerender();
		Tick();

		ASSERT_EQ(first.Instance(), second.Instance());
		EXPECT_EQ(first.Id(), second.Id());
	}

	TEST_F(PrimitiveTest, NotifyDirtiesOnlyConsumers)
	{
		PrimitiveHandle<Counter> provider;
		Probe probe;
		int siblingRenders = 0;

		(void)AddSurface(
			{.Width = 100, .Height = 100, .Title = "notify"},
			[&]() -> mocca::Element
			{
				return mocca::box({
					mocca::component(
						[&]() -> mocca::Element
						{
							provider = useProvidePrimitive(
								counterKey(),
								[]() -> std::shared_ptr<Counter>
								{ return std::make_shared<Counter>(); }
							);

							return mocca::box({
								mocca::component(
									[&]() -> mocca::Element
									{
										probe.Renders++;
										auto* counter = usePrimitive(
											counterKey()
										);
										probe.Value = counter != nullptr
														  ? counter->Value
														  : -1;
										return box(10, 10);
									}
								),
							});
						}
					),
					mocca::component(
						[&]() -> mocca::Element
						{
							siblingRenders++;
							return box(10, 10);
						}
					),
				});
			}
		);

		Tick();
		Tick();

		ASSERT_NE(provider.Instance(), nullptr);
		EXPECT_EQ(probe.Value, 0);

		int rendersBefore = probe.Renders;
		int siblingBefore = siblingRenders;

		provider->Value = 5;
		provider.Notify();
		Tick();

		EXPECT_EQ(probe.Value, 5);
		EXPECT_GT(probe.Renders, rendersBefore);
		EXPECT_EQ(siblingRenders, siblingBefore);
	}

	TEST_F(PrimitiveTest, ConsumerSeesNullBeforeProvider)
	{
		bool sawNull = false;

		(void)AddSurface(
			{.Width = 100, .Height = 100, .Title = "no-provider"},
			[&]() -> mocca::Element
			{
				sawNull = usePrimitive(counterKey()) == nullptr;
				return box(10, 10);
			}
		);

		Tick();
		EXPECT_TRUE(sawNull);
	}

	TEST_F(PrimitiveTest, PrimitiveRefNotifiesResolvedInstance)
	{
		PrimitiveHandle<Counter> provider;
		PrimitiveRef<Counter> ref;
		std::function<void()> notify;
		int probeRenders = 0;

		(void)AddSurface(
			{.Width = 100, .Height = 100, .Title = "ref"},
			[&]() -> mocca::Element
			{
				provider = useProvidePrimitive(
					counterKey(),
					[]() -> std::shared_ptr<Counter>
					{ return std::make_shared<Counter>(); }
				);
				if (ref.Get() == nullptr)
				{
					ref = PrimitiveRef<Counter>{provider.Shared()};
					notify = [ref]() -> void { ref.Notify(); };
				}

				return box(
					std::vector<mocca::Element>{
						mocca::component(
							[&]() -> mocca::Element
							{
								probeRenders++;
								auto* counter = usePrimitive(counterKey());
								(void)counter;
								return box(10, 10);
							}
						),
					}
				);
			}
		);

		Tick();
		ASSERT_TRUE(notify);

		int before = probeRenders;
		provider->Value = 1;
		notify();
		Tick();

		EXPECT_GT(probeRenders, before);
	}
}
