#include "TestSupport.h"
#include "core/Context.h"
#include "core/Hooks.h"
#include "core/Node.h"
#include "yoga/YGNode.h"
#include "yoga/YGNodeLayout.h"

namespace mtest
{
	using mocca::BoxDescriptor;
	using mocca::Element;
	using mocca::ElementKey;
	using mocca::FragmentElement;
	using namespace mocca::styles;

	class FragmentTest : public SurfaceTest
	{
	public:
		explicit FragmentTest(const char* id = "mocca.test.fragment")
			: SurfaceTest(id)
		{
		}
	};

	static auto FragmentRows(bool fragmented) -> Element
	{
		auto items = std::vector<Element>{
			box(20, 20, mocca::colors::Red),
			box(30, 30, mocca::colors::Green),
			box(40, 40, mocca::colors::Blue),
		};

		std::vector<Element> children;
		if (fragmented)
		{
			children.push_back(mocca::fragment(std::move(items)));
		}
		else
		{
			children = std::move(items);
		}

		return mocca::box(
			BoxDescriptor{
				.Style =
					{
						Width(px(200)),
						Height(px(100)),
						FlexDirection(FlexDirections::Row),
						GapHorizontal(px(7)),
						Padding(px(5)),
					},
				.Children = std::move(children),
			}
		);
	}

	TEST_F(FragmentTest, ChildrenLayOutDirect)
	{
		auto* direct = AddSurface(
			{.Width = 200, .Height = 100, .Title = "direct"},
			[]() -> Element { return FragmentRows(false); }
		);
		auto* fragmented = AddSurface(
			{.Width = 200, .Height = 100, .Title = "fragmented"},
			[]() -> Element { return FragmentRows(true); }
		);

		Tick();

		auto* directRoot = direct->Tree();
		auto* fragmentRoot = fragmented->Tree();
		ASSERT_NE(directRoot, nullptr);
		ASSERT_NE(fragmentRoot, nullptr);

		ASSERT_EQ(directRoot->Children.size(), 3U);
		ASSERT_EQ(fragmentRoot->Children.size(), 1U);

		auto* fragment = fragmentRoot->Children[0].get();
		ASSERT_TRUE(fragment->IsFragment());
		ASSERT_EQ(fragment->YogaNode, nullptr)
			<< "nested fragment does not own a Yoga node";
		ASSERT_EQ(fragment->Children.size(), 3U);

		EXPECT_EQ(YGNodeGetChildCount(fragmentRoot->YogaNode), 3U)
			<< "fragment children must be direct";

		for (std::size_t i = 0; i < 3; ++i)
		{
			auto* expected = directRoot->Children[i]->YogaNode;
			auto* actual = fragment->Children[i]->YogaNode;
			ASSERT_NE(actual, nullptr);
			EXPECT_FLOAT_EQ(YGNodeLayoutGetLeft(actual), YGNodeLayoutGetLeft(expected));
			EXPECT_FLOAT_EQ(YGNodeLayoutGetTop(actual), YGNodeLayoutGetTop(expected));
			EXPECT_FLOAT_EQ(
				YGNodeLayoutGetWidth(actual),
				YGNodeLayoutGetWidth(expected)
			);
			EXPECT_FLOAT_EQ(
				YGNodeLayoutGetHeight(actual),
				YGNodeLayoutGetHeight(expected)
			);
		}
	}

	TEST_F(FragmentTest, FragmentRootLaysOutChildren)
	{
		auto* s = AddSurface(
			{.Width = 100, .Height = 100, .Title = "fragment root"},
			[]() -> Element
			{
				auto root = mocca::fragment({
					box(10, 20, mocca::colors::Red),
					box(30, 40, mocca::colors::Blue),
				});
				root.Style = {FlexDirection(FlexDirections::Column)};
				return root;
			}
		);

		Tick();

		auto* root = s->Tree();
		ASSERT_NE(root, nullptr);
		ASSERT_TRUE(root->IsFragment());
		ASSERT_NE(root->YogaNode, nullptr)
			<< "fragment surface root needs a layout root";
		ASSERT_EQ(root->Children.size(), 2U);
		EXPECT_EQ(YGNodeGetChildCount(root->YogaNode), 2U);

		EXPECT_FLOAT_EQ(
			YGNodeLayoutGetWidth(root->Children[0]->YogaNode),
			10.0F
		);
		EXPECT_FLOAT_EQ(
			YGNodeLayoutGetTop(root->Children[1]->YogaNode),
			20.0F
		);
	}

	TEST_F(FragmentTest, KeyedChildrenReconcileInsideFragment)
	{
		struct State
		{
			std::function<void()> Flip;
			mocca::NodeRef* One = nullptr;
			mocca::NodeRef* Two = nullptr;
			bool Flipped = false;
		} st;

		auto* s = AddSurface(
			{.Width = 100, .Height = 100, .Title = "fragment keys"},
			[&]() -> Element
			{
				auto [flipped, setFlipped] = mocca::useState(false);
				st.Flipped = flipped;
				st.Flip = [setFlipped, flipped]() -> void
				{ setFlipped(!flipped); };

				mocca::ComponentDescriptor oneDesc{};
				oneDesc.Key = ElementKey(1);
				oneDesc.Fn = [&]() -> Element
				{
					st.One = mocca::useNode();
					return box(
						BoxDescriptor{
							.Style = {Width(px(20)), Height(px(20))},
							.Ref = st.One,
						}
					);
				};
				auto one = mocca::component(oneDesc);

				mocca::ComponentDescriptor twoDesc{};
				twoDesc.Key = ElementKey(2);
				twoDesc.Fn = [&]() -> Element
				{
					st.Two = mocca::useNode();
					return box(
						BoxDescriptor{
							.Style = {Width(px(30)), Height(px(30))},
							.Ref = st.Two,
						}
					);
				};
				auto two = mocca::component(twoDesc);

				std::vector<Element> children;
				if (flipped)
				{
					children = {std::move(two), std::move(one)};
				}
				else
				{
					children = {std::move(one), std::move(two)};
				}

				return mocca::box(
					BoxDescriptor{
						.Style = {Width(px(100)), Height(px(100))},
						.Children = {mocca::fragment(std::move(children))},
					}
				);
			}
		);

		Tick();

		ASSERT_TRUE(st.Flip);
		ASSERT_NE(st.One, nullptr);
		ASSERT_NE(st.Two, nullptr);
		ASSERT_TRUE(st.One->Valid());
		ASSERT_TRUE(st.Two->Valid());

		auto oneBoxId = st.One->Id();
		auto twoBoxId = st.Two->Id();

		auto* root = s->Tree();
		ASSERT_NE(root, nullptr);
		auto* fragment = root->Children[0].get();
		ASSERT_TRUE(fragment->IsFragment());
		ASSERT_EQ(fragment->Children.size(), 2U);
		auto oneId = fragment->Children[0]->Id;
		auto twoId = fragment->Children[1]->Id;

		st.Flip();
		Tick();

		ASSERT_TRUE(st.Flipped);
		fragment = s->Tree()->Children[0].get();
		ASSERT_TRUE(fragment->IsFragment());
		ASSERT_EQ(fragment->Children.size(), 2U);
		EXPECT_EQ(fragment->Children[0]->Key, ElementKey(2));
		EXPECT_EQ(fragment->Children[1]->Key, ElementKey(1));
		EXPECT_EQ(fragment->Children[0]->Id, twoId)
			<< "keyed children must keep identity";
		EXPECT_EQ(fragment->Children[1]->Id, oneId);
		EXPECT_EQ(st.One->Id(), oneBoxId);
		EXPECT_EQ(st.Two->Id(), twoBoxId);
	}

	TEST_F(FragmentTest, NoPaintNoHitTest)
	{
		auto fragmentColor = mocca::Color(1, 2, 3);
		auto firstColor = mocca::Color(4, 5, 6);
		auto secondColor = mocca::Color(7, 8, 9);
		auto parentColor = mocca::Color(10, 11, 12);

		auto* s = AddSurface(
			{.Width = 200, .Height = 200, .Title = "fragment paint"},
			[&]() -> Element
			{
				auto child = mocca::fragment({
					box(20, 20, firstColor),
					box(30, 30, secondColor),
				});
				child.Style = {BackgroundColor(fragmentColor)};

				return mocca::box(
					BoxDescriptor{
						.Style =
							{
								Width(px(200)),
								Height(px(200)),
								BackgroundColor(parentColor),
							},
						.Children = {std::move(child)},
					}
				);
			}
		);

		Tick();

		auto commands = commandsOf(*s);
		EXPECT_TRUE(rectHasColor(commands, firstColor));
		EXPECT_TRUE(rectHasColor(commands, secondColor));
		EXPECT_TRUE(rectHasColor(commands, parentColor));
		EXPECT_FALSE(rectHasColor(commands, fragmentColor))
			<< "fragment does not paint";

		auto* root = s->Tree();
		ASSERT_NE(root, nullptr);
		ASSERT_EQ(root->Children.size(), 1U);
		auto* fragment = root->Children[0].get();
		ASSERT_TRUE(fragment->IsFragment());

		EXPECT_EQ(
			mocca::detail::Node::HitTest(root, 10.0F, 10.0F),
			fragment->Children[0].get()
		);
		EXPECT_EQ(
			mocca::detail::Node::HitTest(root, 25.0F, 25.0F),
			fragment->Children[1].get()
		);
		EXPECT_EQ(mocca::detail::Node::HitTest(root, 150.0F, 150.0F), root);
		EXPECT_NE(
			mocca::detail::Node::HitTest(root, 150.0F, 150.0F),
			fragment
		) << "fragment has no hit test";
	}

	TEST_F(FragmentTest, FocusTraversalEntersFragmentChildren)
	{
		mocca::NodeRef* first = nullptr;
		mocca::NodeRef* second = nullptr;

		auto* s = AddSurface(
			{.Width = 100, .Height = 100, .Title = "fragment focus"},
			[&]() -> Element
			{
				first = mocca::useNode();
				second = mocca::useNode();

				return mocca::box(
					BoxDescriptor{
						.Style = {Width(px(100)), Height(px(100))},
						.Children = {
							mocca::fragment({
								mocca::box(
									BoxDescriptor{
										.Style =
											{Width(px(10)), Height(px(10))},
										.Ref = first,
										.Focus = mocca::FocusMode::Tab,
									}
								),
								mocca::box(
									BoxDescriptor{
										.Style =
											{Width(px(10)), Height(px(10))},
										.Ref = second,
										.Focus = mocca::FocusMode::Tab,
									}
								),
							}),
						},
					}
				);
			}
		);

		Tick();

		ASSERT_NE(first, nullptr);
		ASSERT_NE(second, nullptr);
		ASSERT_TRUE(first->Valid());
		ASSERT_TRUE(second->Valid());

		s->FocusNext();
		EXPECT_EQ(s->GetFocusedNode(), first->Id());

		s->FocusNext();
		EXPECT_EQ(s->GetFocusedNode(), second->Id());

		s->FocusNext();
		EXPECT_EQ(s->GetFocusedNode(), first->Id());
	}

	TEST_F(FragmentTest, EventsBubbleThroughFragment)
	{
		int seen = 0;
		mocca::NodeRef* child = nullptr;

		auto* s = AddSurface(
			{.Width = 100, .Height = 100, .Title = "fragment events"},
			[&]() -> Element
			{
				child = mocca::useNode();

				auto group = mocca::fragment({
					mocca::box(
						BoxDescriptor{
							.Style = {Width(px(10)), Height(px(10))},
							.Ref = child,
						}
					),
				});
				group.Events = mocca::EventView::From(
					mocca::EventView{
						mocca::on(
							mocca::events::A11yAction,
							[&](mocca::A11yActionEvent&) -> void { seen++; }
						),
					}
				);

				return mocca::box(
					BoxDescriptor{
						.Style = {Width(px(100)), Height(px(100))},
						.Children = {std::move(group)},
					}
				);
			}
		);

		Tick();

		ASSERT_NE(child, nullptr);
		ASSERT_TRUE(child->Valid());

		s->DispatchA11yAction({
			.Target = child->Id(),
			.Action = mocca::A11yAction::Expand,
		});

		EXPECT_EQ(seen, 1)
			<< "events bubble";
	}

	TEST_F(FragmentTest, FragmentReturnedByProviderPreservesScope)
	{
		int first = -1;
		int second = -1;

		auto* s = AddSurface(
			{.Width = 100, .Height = 100, .Title = "fragment context"},
			[&]() -> Element
			{
				return mocca::box(
					BoxDescriptor{
						.Style = {Width(px(100)), Height(px(100))},
						.Children = {
							mocca::component(
								[&]() -> Element
								{
									mocca::useContext()->Provide("test.fragment", 11);
									return mocca::fragment({
										mocca::component(
											[&]() -> Element
											{
												first = mocca::useContext()->Get(
													"test.fragment",
													-1
												);
												return box(10, 10);
											}
										),
										mocca::component(
											[&]() -> Element
											{
												second = mocca::useContext()->Get(
													"test.fragment",
													-1
												);
												return box(10, 10);
											}
										),
									});
								}
							),
						},
					}
				);
			}
		);

		Tick();

		EXPECT_EQ(first, 11);
		EXPECT_EQ(second, 11);

		auto* root = s->Tree();
		ASSERT_NE(root, nullptr);
		ASSERT_EQ(root->Children.size(), 1U);
		auto* provider = root->Children[0].get();
		ASSERT_TRUE(provider->IsComponent());
		ASSERT_EQ(provider->Children.size(), 1U);
		auto* fragment = provider->Children[0].get();
		ASSERT_TRUE(fragment->IsFragment());
		EXPECT_EQ(fragment->Parent, provider)
			<< "provider component must stay the fragment ancestor";
	}
}
