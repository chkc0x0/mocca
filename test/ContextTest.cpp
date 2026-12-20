#include "TestSupport.h"
#include "core/Context.h"
#include "core/Hooks.h"

namespace mtest
{
	using ContextTest = SurfaceTest;

	TEST_F(ContextTest, NestedProvidersAndFallback)
	{
		int outside = 0;
		int overridden = 0;
		int inner = 0;
		int fallback = 0;

		(void)AddSurface(
			{
				.Width = 100,
				.Height = 100,
				.Title = "context",
			},
			[&]() -> mocca::Element
			{
				mocca::useContext()->Provide("test.count", 1, -1);
				return mocca::box({
					mocca::component(
						[&]() -> mocca::Element
						{
							outside = mocca::useContext()->Get("test.count", -1);
							fallback = mocca::useContext()->Get("test.fallback", 7);
							return box(10, 10);
						}
					),
					mocca::component(
						[&]() -> mocca::Element
						{
							mocca::useContext()->Provide("test.count", 2);
							return mocca::box({
								mocca::component(
									[&]() -> mocca::Element
									{
										overridden = mocca::useContext()->Get(
											"test.count",
											-1
										);
										inner = mocca::useContext()->Get(
											"test.inner",
											42
										);
										return box(10, 10);
									}
								),
							});
						}
					),
				});
			}
		);

		Tick();

		EXPECT_EQ(outside, 1);
		EXPECT_EQ(overridden, 2);
		EXPECT_EQ(inner, 42);
		EXPECT_EQ(fallback, 7);
	}

	TEST_F(ContextTest, CrossSurfaceConsumerUpdates)
	{
		struct State
		{
			std::function<void(int)> Set;
			mocca::Surface* Child = nullptr;
			int RootRenders = 0;
			int ProviderRenders = 0;
			int SiblingRenders = 0;
			int ChildRenders = 0;
			int ChildValue = -1000;
			bool ChildCreated = false;
		} st;

		(void)AddSurface(
			{
				.Width = 100,
				.Height = 100,
				.Title = "context",
			},
			[&]() -> mocca::Element
			{
				st.RootRenders++;
				return mocca::box({
					mocca::component(
						[&]() -> mocca::Element
						{
							st.ProviderRenders++;
							auto [v, setV] = mocca::useState(0);
							st.Set = [setV](int x) -> void { setV(x); };
							mocca::useContext()->Provide("test.count", v);

							if (!st.ChildCreated)
							{
								st.ChildCreated = true;
								st.Child = mocca::useContext()->CreateSurface({
									.Width = 50,
									.Height = 50,
									.Title = "child",
									.Root = [&]() -> mocca::Element
									{
										st.ChildRenders++;
										st.ChildValue = mocca::useContext()->Get(
											"test.count",
											-1
										);
										return box(10, 10);
									},
								});
							}

							return box(10, 10);
						}
					),
					mocca::component(
						[&]() -> mocca::Element
						{
							st.SiblingRenders++;
							return box(10, 10);
						}
					),
				});
			}
		);

		Tick();
		Tick();

		ASSERT_TRUE(st.Set);
		ASSERT_NE(st.Child, nullptr);
		EXPECT_EQ(st.ChildValue, 0);

		int rootBefore = st.RootRenders;
		int providerBefore = st.ProviderRenders;
		int siblingBefore = st.SiblingRenders;
		int childBefore = st.ChildRenders;

		st.Set(5);
		Tick();

		EXPECT_EQ(st.ChildValue, 5);
		EXPECT_EQ(st.RootRenders, rootBefore)
			<< "partial provider update must not rerender the root";
		EXPECT_EQ(st.SiblingRenders, siblingBefore)
			<< "unrelated sibling must not rerender";
		EXPECT_EQ(st.ProviderRenders, providerBefore + 1);
		EXPECT_EQ(st.ChildRenders, childBefore + 1)
			<< "child surface consumer must be invalidated";
	}

	TEST_F(ContextTest, ProviderMountUnmountAcrossSurfaces)
	{
		struct State
		{
			std::function<void(bool)> Set;
			mocca::Surface* Child = nullptr;
			int ChildRenders = 0;
			int ChildValue = -1000;
			bool ChildCreated = false;
		} st;

		(void)AddSurface(
			{
				.Width = 100,
				.Height = 100,
				.Title = "context",
			},
			[&]() -> mocca::Element
			{
				return mocca::box({
					mocca::component(
						[&]() -> mocca::Element
						{
							auto [on, setOn] = mocca::useState(false);
							st.Set = [setOn](bool v) -> void { setOn(v); };
							if (on)
							{
								mocca::useContext()->Provide("test.count", 9);
							}

							if (!st.ChildCreated)
							{
								st.ChildCreated = true;
								st.Child = mocca::useContext()->CreateSurface({
									.Width = 50,
									.Height = 50,
									.Title = "child",
									.Root = [&]() -> mocca::Element
									{
										st.ChildRenders++;
										st.ChildValue = mocca::useContext()->Get(
											"test.count",
											-1
										);
										return box(10, 10);
									},
								});
							}

							return box(10, 10);
						}
					),
				});
			}
		);

		Tick();
		Tick();

		ASSERT_TRUE(st.Set);
		ASSERT_NE(st.Child, nullptr);
		EXPECT_EQ(st.ChildValue, -1)
			<< "consumers must use the fallback before a provider mounts";

		int before = st.ChildRenders;
		st.Set(true);
		Tick();

		EXPECT_EQ(st.ChildValue, 9);
		EXPECT_GE(st.ChildRenders, before + 1)
			<< "provider mount must invalidate the child consumer";

		before = st.ChildRenders;
		st.Set(false);
		Tick();

		EXPECT_EQ(st.ChildValue, -1)
			<< "provider unmount must restore the fallback";
		EXPECT_GE(st.ChildRenders, before + 1)
			<< "provider unmount must invalidate the child consumer";
	}

	TEST_F(ContextTest, RemovedProviderFallsBack)
	{
		struct State
		{
			std::function<void(bool)> Set;
			mocca::Surface* Child = nullptr;
			int ChildRenders = 0;
			int ChildValue = -1000;
			bool ChildCreated = false;
		} st;

		(void)AddSurface(
			{
				.Width = 100,
				.Height = 100,
				.Title = "context",
			},
			[&]() -> mocca::Element
			{
				auto [show, setShow] = mocca::useState(true);
				st.Set = [setShow](bool v) -> void { setShow(v); };

				if (!show)
				{
					return box(10, 10);
				}

				return mocca::box({
					mocca::component(
						[&]() -> mocca::Element
						{
							mocca::useContext()->Provide("test.count", 3);

							if (!st.ChildCreated)
							{
								st.ChildCreated = true;
								st.Child = mocca::useContext()->CreateSurface({
									.Width = 50,
									.Height = 50,
									.Title = "child",
									.Root = [&]() -> mocca::Element
									{
										st.ChildRenders++;
										st.ChildValue = mocca::useContext()->Get(
											"test.count",
											-1
										);
										return box(10, 10);
									},
								});
							}

							return box(10, 10);
						}
					),
				});
			}
		);

		Tick();
		Tick();

		ASSERT_TRUE(st.Set);
		ASSERT_NE(st.Child, nullptr);
		EXPECT_EQ(st.ChildValue, 3);

		int before = st.ChildRenders;
		st.Set(false);
		Tick();

		EXPECT_EQ(st.ChildValue, -1)
			<< "removing provider must restore the fallback";
		EXPECT_GE(st.ChildRenders, before + 1)
			<< "removing provider must invalidate its consumers";
	}

	TEST_F(ContextTest, ChildSurfaceInheritsStyles)
	{
		mocca::Surface* child = nullptr;
		bool created = false;

		auto* parent = AddSurface(
			{.Width = 200, .Height = 200, .Title = "parent"},
			[&]() -> mocca::Element
			{
				if (!created)
				{
					created = true;
					child = mocca::useContext()->CreateSurface({
						.Width = 50,
						.Height = 50,
						.Title = "child",
						.Root = []() -> mocca::Element
						{
							return mocca::box(
								{.Children = {mocca::text("hi")}}
							);
						},
					});
				}

				return mocca::box({
					.Style = {
						mocca::styles::TextColor(mocca::Color(0xff0000)),
						mocca::styles::FontSize(mocca::styles::px(22)),
					},
				});
			}
		);

		Tick(2);

		ASSERT_NE(parent, nullptr);
		ASSERT_NE(child, nullptr);
		ASSERT_NE(child->Tree(), nullptr);

		const auto& parentStyle = parent->Tree()->ResolveStyle();
		const auto& childStyle = child->Tree()->ResolveStyle();

		EXPECT_EQ(
			childStyle.Get<mocca::styles::StyleProperty::TextColor>(),
			parentStyle.Get<mocca::styles::StyleProperty::TextColor>()
		) << "child surface must inherit the parent's text color";
		EXPECT_FLOAT_EQ(
			childStyle.Get<mocca::styles::StyleProperty::FontSize>().Value,
			parentStyle.Get<mocca::styles::StyleProperty::FontSize>().Value
		) << "child surface must inherit the parent's font size";
	}
}
