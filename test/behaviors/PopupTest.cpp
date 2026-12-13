#include "../TestSupport.h"
#include "behaviors/Motion.h"
#include "behaviors/Popup.h"
#include "core/Hooks.h"
#include "core/NodeRef.h"
#include "core/Surface.h"
#include <memory>
#include <optional>
#include <utility>

namespace mtest
{
	using PopupTest = SurfaceTest;
	using namespace mocca::behaviors;

	struct PopupHarness
	{
		class Popup Popup;
		mocca::NodeRef* Trigger = nullptr;
		std::function<void(bool)> SetOpen;
		std::vector<bool> OpenChanges;
		std::vector<ChangeReason> Reasons;
		int ContentRenders = 0;
	};

	auto makePopupSurface(
		SurfaceTest& test,
		const std::shared_ptr<PopupHarness>& out,
		const PopupOptions& options,
		float triggerOffsetY = 0.0F,
		mocca::FocusMode triggerFocus = mocca::FocusMode::None
	) -> mocca::Surface*
	{
		return test.AddSurface(
			{.Width = 400, .Height = 400, .Title = "popup"},
			[out, options, triggerOffsetY, triggerFocus]() -> mocca::Element
			{
				auto [open, setOpen] = mocca::useState(false);

				PopupOptions opts = options;
				opts.Open = std::optional<bool>(open);
				opts.OnOpenChange =
					[raw = out.get(),
					 setOpen](bool value, ChangeDetails& details) -> void
				{
					raw->OpenChanges.push_back(value);
					raw->Reasons.push_back(details.Reason);
					setOpen(value);
				};

				out->SetOpen = [setOpen](bool next) -> void { setOpen(next); };
				out->Trigger = mocca::useNode();

				PopupOptions opts2 = std::move(opts);
				opts2.Trigger = out->Trigger;
				out->Popup = usePopup(std::move(opts2));

				return mocca::box({
					.Style =
						{
							mocca::styles::Width(mocca::styles::px(400)),
							mocca::styles::Height(mocca::styles::px(400)),
						},
					.Children = {
						mocca::box({
							.Style =
								{
									mocca::styles::Margin(
										mocca::styles::px(triggerOffsetY),
										mocca::styles::px(0),
										mocca::styles::px(0),
										mocca::styles::px(0)
									),
									mocca::styles::Width(mocca::styles::px(80)),
									mocca::styles::Height(
										mocca::styles::px(24)
									),
								},
							.Ref = out->Trigger,
							.Focus = triggerFocus,
						}),
					},
				});
			}
		);
	}

	auto popupContent(int* renders) -> mocca::ComponentFn
	{
		return [renders]() -> mocca::Element
		{
			if (renders != nullptr)
			{
				(*renders)++;
			}
			return mocca::box({
				.Style = {
					mocca::styles::Width(mocca::styles::px(120)),
					mocca::styles::Height(mocca::styles::px(80)),
				},
			});
		};
	}

	TEST_F(PopupTest, ClosedByDefaultCreatesNoSurface)
	{
		auto h = std::make_shared<PopupHarness>();
		makePopupSurface(*this, h, {.Content = popupContent(nullptr)});
		Tick();

		EXPECT_FALSE(h->Popup.IsOpen());
		EXPECT_EQ(h->Popup.GetSurface(), nullptr);
	}

	TEST_F(PopupTest, OpeningCreatesChildSurface)
	{
		auto h = std::make_shared<PopupHarness>();
		auto* parent = makePopupSurface(
			*this,
			h,
			{.Content = popupContent(&h->ContentRenders)}
		);
		Tick();

		h->SetOpen(true);
		Tick(2);

		EXPECT_TRUE(h->Popup.IsOpen());
		auto* surface = h->Popup.GetSurface();
		ASSERT_NE(surface, nullptr);
		EXPECT_EQ(surface->GetParent(), parent);
		EXPECT_EQ(surface->GetState(), mocca::SurfaceState::Alive);
		EXPECT_GE(h->ContentRenders, 1);
	}

	TEST_F(PopupTest, PlacedBelowTriggerByDefault)
	{
		auto h = std::make_shared<PopupHarness>();
		makePopupSurface(*this, h, {.Content = popupContent(nullptr)});
		Tick();

		h->SetOpen(true);
		Tick(3);

		auto* surface = h->Popup.GetSurface();
		ASSERT_NE(surface, nullptr);

		auto frame = surface->GetFrame();
		EXPECT_GE(frame.Y, 24.0F);
		EXPECT_FLOAT_EQ(frame.Height, 80.0F);

		auto placement = h->Popup.Placement();
		EXPECT_EQ(placement.Side, PopupSide::Bottom);
		EXPECT_EQ(placement.PreferredSide, PopupSide::Bottom);
	}

	TEST_F(PopupTest, FlippedWhenNoRoomBelow)
	{
		auto h = std::make_shared<PopupHarness>();
		makePopupSurface(
			*this,
			h,
			{
				.Content = popupContent(nullptr),
				.Placement = {.Side = PopupSide::Bottom},
			},
			350.0F
		);
		Tick();

		h->SetOpen(true);
		Tick(3);

		auto* surface = h->Popup.GetSurface();
		ASSERT_NE(surface, nullptr);
		EXPECT_TRUE(h->Popup.Placement().Flipped);
		EXPECT_LT(surface->GetFrame().Y, 350.0F);
	}

	TEST_F(PopupTest, EscapeClosesAndReportsReason)
	{
		auto h = std::make_shared<PopupHarness>();
		auto* parent =
			makePopupSurface(*this, h, {.Content = popupContent(nullptr)});
		Tick();

		h->SetOpen(true);
		Tick(2);

		auto* surface = h->Popup.GetSurface();
		ASSERT_NE(surface, nullptr);
		EXPECT_TRUE(surface->DismissOnEscape());

		InputSequence{}.Key(mocca::KeyCode::Escape).Flush(*parent);
		Tick(3);

		EXPECT_FALSE(h->Popup.IsOpen());
		ASSERT_FALSE(h->OpenChanges.empty());
		EXPECT_FALSE(h->OpenChanges.back());
		EXPECT_EQ(h->Reasons.back(), ChangeReason::Escape);
	}

	TEST_F(PopupTest, OutsidePressClosesNonModal)
	{
		auto h = std::make_shared<PopupHarness>();
		auto* parent = makePopupSurface(
			*this,
			h,
			{
				.Content = popupContent(nullptr),
				.DismissOnEscape = false,
				.DismissOnOutsidePress = true,
			}
		);
		Tick();

		h->SetOpen(true);
		Tick(2);

		auto* surface = h->Popup.GetSurface();
		ASSERT_NE(surface, nullptr);
		EXPECT_FALSE(surface->DismissOnEscape());
		EXPECT_TRUE(surface->DismissOnOutsidePress());

		click(*parent, 5.0F, 200.0F);
		Tick(3);

		ASSERT_FALSE(h->OpenChanges.empty());
		EXPECT_FALSE(h->OpenChanges.back());
		EXPECT_EQ(h->Reasons.back(), ChangeReason::OutsidePress);
	}

	TEST_F(PopupTest, ModalBlocksParentInput)
	{
		auto h = std::make_shared<PopupHarness>();
		auto* parent = makePopupSurface(
			*this,
			h,
			{
				.Content = popupContent(nullptr),
				.Modal = true,
			}
		);
		Tick();

		h->SetOpen(true);
		Tick(2);

		auto* surface = h->Popup.GetSurface();
		ASSERT_NE(surface, nullptr);
		EXPECT_TRUE(surface->IsModal());

		click(*parent, 5.0F, 200.0F);
		Tick(2);

		EXPECT_TRUE(h->Popup.IsOpen());
	}

	TEST_F(PopupTest, ClosingDestroysSurface)
	{
		auto h = std::make_shared<PopupHarness>();
		makePopupSurface(*this, h, {.Content = popupContent(nullptr)});
		Tick();

		h->SetOpen(true);
		Tick(2);
		ASSERT_NE(h->Popup.GetSurface(), nullptr);

		h->SetOpen(false);
		RunUntil([h]() -> bool { return h->Popup.GetSurface() == nullptr; });

		EXPECT_FALSE(h->Popup.IsOpen());
		EXPECT_EQ(h->Popup.GetSurface(), nullptr);
	}

	TEST_F(PopupTest, PresenceHoldsSurfaceDuringExit)
	{
		auto h = std::make_shared<PopupHarness>();
		makePopupSurface(
			*this,
			h,
			{
				.Content = popupContent(nullptr),
				.EnterDuration = 0.05F,
				.ExitDuration = 0.10F,
			}
		);
		Tick();

		h->SetOpen(true);
		Tick(2);
		ASSERT_NE(h->Popup.GetSurface(), nullptr);
		auto* surface = h->Popup.GetSurface();

		h->SetOpen(false);
		Tick(2);

		EXPECT_FALSE(h->Popup.IsOpen());
		ASSERT_NE(h->Popup.GetSurface(), nullptr)
			<< "the surface must survive its exit animation";
		EXPECT_EQ(h->Popup.GetSurface(), surface);
		EXPECT_EQ(surface->GetState(), mocca::SurfaceState::Zombie);

		RunUntil([h]() -> bool { return h->Popup.GetSurface() == nullptr; });
		EXPECT_EQ(h->Popup.GetSurface(), nullptr);
	}

	TEST_F(PopupTest, FocusRoutesToPopupAndRestoresToTrigger)
	{
		auto h = std::make_shared<PopupHarness>();
		auto popupFocusable = std::make_shared<mocca::NodeRef*>(nullptr);

		auto* parent = makePopupSurface(
			*this,
			h,
			{
				.Content = [popupFocusable]() -> mocca::Element
				{
					auto* ref = mocca::useNode();
					*popupFocusable = ref;
					return mocca::box({
						.Style =
							{
								mocca::styles::Width(mocca::styles::px(100)),
								mocca::styles::Height(mocca::styles::px(40)),
							},
						.Ref = ref,
						.Focus = mocca::FocusMode::Tab,
					});
				},
				.AutoFocus = true,
				.EnterDuration = 0.0F,
				.ExitDuration = 0.0F,
			},
			0.0F,
			mocca::FocusMode::Tab
		);
		Tick();
		ASSERT_NE(h->Trigger, nullptr);

		parent->FocusNode(
			h->Trigger->Id(),
			mocca::FocusReason::Programmatic,
			true
		);
		Tick(2);
		EXPECT_EQ(parent->GetEffectiveFocus(), h->Trigger->Id());

		h->SetOpen(true);
		Tick(3);
		ASSERT_NE(h->Popup.GetSurface(), nullptr);
		ASSERT_NE(*popupFocusable, nullptr);
		EXPECT_EQ(parent->GetEffectiveFocus(), (*popupFocusable)->Id())
			<< "keys on the parent must route into the popup surface";

		h->SetOpen(false);
		RunUntil(
			[parent, h]() -> bool
			{ return parent->GetEffectiveFocus() == h->Trigger->Id(); }
		);
		EXPECT_EQ(parent->GetEffectiveFocus(), h->Trigger->Id())
			<< "focus must return to the trigger on close";
	}

	TEST_F(PopupTest, ScrollDismissal)
	{
		auto h = std::make_shared<PopupHarness>();
		auto* parent = makePopupSurface(
			*this,
			h,
			{
				.Content = popupContent(nullptr),
				.DismissOnEscape = false,
				.DismissOnOutsidePress = false,
				.DismissOnScroll = true,
			}
		);
		Tick();

		h->SetOpen(true);
		Tick(2);
		ASSERT_NE(h->Popup.GetSurface(), nullptr);
		EXPECT_TRUE(h->Popup.GetSurface()->DismissOnScroll());

		InputSequence{}.Scroll(5.0F, 200.0F, 0.0F, 1.0F).Flush(*parent);
		Tick(3);

		ASSERT_FALSE(h->OpenChanges.empty());
		EXPECT_FALSE(h->OpenChanges.back());
	}

	TEST_F(PopupTest, ContentResizeUpdatesFrame)
	{
		auto h = std::make_shared<PopupHarness>();
		auto height = std::make_shared<float>(40.0F);

		makePopupSurface(
			*this,
			h,
			{
				.Content = [height]() -> mocca::Element
				{
					return mocca::box({
						.Style = {
							mocca::styles::Width(mocca::styles::px(100)),
							mocca::styles::Height(mocca::styles::px(*height)),
						},
					});
				},
			}
		);
		Tick();

		h->SetOpen(true);
		Tick(3);

		auto* surface = h->Popup.GetSurface();
		ASSERT_NE(surface, nullptr);
		EXPECT_FLOAT_EQ(surface->GetFrame().Height, 40.0F);

		*height = 90.0F;
		surface->MarkDirty();
		Tick(3);

		EXPECT_FLOAT_EQ(surface->GetFrame().Height, 90.0F);
	}

	TEST_F(PopupTest, ClampsToViewportWhenContentTooLarge)
	{
		auto h = std::make_shared<PopupHarness>();
		makePopupSurface(
			*this,
			h,
			{
				.Content = []() -> mocca::Element
				{
					return mocca::box({
						.Style = {
							mocca::styles::Width(mocca::styles::px(900)),
							mocca::styles::Height(mocca::styles::px(900)),
						},
					});
				},
			}
		);
		Tick();

		h->SetOpen(true);
		Tick(3);

		auto* surface = h->Popup.GetSurface();
		ASSERT_NE(surface, nullptr);
		EXPECT_LE(surface->GetFrame().Width, 400.0F);
		EXPECT_LE(surface->GetFrame().Height, 400.0F);
		EXPECT_TRUE(h->Popup.Placement().Clamped);
	}

	TEST_F(PopupTest, AutoFocusesFirstFocusableContent)
	{
		auto h = std::make_shared<PopupHarness>();
		auto popupFocusable = std::make_shared<mocca::NodeRef*>(nullptr);

		makePopupSurface(
			*this,
			h,
			{
				.Content = [popupFocusable]() -> mocca::Element
				{
					auto* ref = mocca::useNode();
					*popupFocusable = ref;
					return mocca::box({
						.Style =
							{
								mocca::styles::Width(mocca::styles::px(100)),
								mocca::styles::Height(mocca::styles::px(40)),
							},
						.Ref = ref,
						.Focus = mocca::FocusMode::Tab,
					});
				},
				.AutoFocus = true,
			}
		);
		Tick();

		h->SetOpen(true);
		Tick(3);

		auto* surface = h->Popup.GetSurface();
		ASSERT_NE(surface, nullptr);
		ASSERT_NE(*popupFocusable, nullptr);
		EXPECT_EQ(surface->GetFocusedNode(), (*popupFocusable)->Id());
	}

	struct PresenceProbe
	{
		bool Present = false;
		bool Open = false;
		bool Exiting = false;
		float Progress = 0.0F;
		std::function<void(bool)> SetOpen;
	};

	TEST_F(PopupTest, PresenceTracksOpenAndExit)
	{
		auto probe = std::make_shared<PresenceProbe>();

		AddSurface(
			{.Width = 100, .Height = 100, .Title = "presence"},
			[probe]() -> mocca::Element
			{
				auto [open, setOpen] = mocca::useState(false);
				probe->SetOpen = [setOpen](bool next) -> void
				{ setOpen(next); };

				auto presence = useSurfacePresence({
					.Present = open,
					.EnterDuration = 0.08F,
					.ExitDuration = 0.08F,
				});

				probe->Present = presence.IsPresent();
				probe->Open = presence.IsOpen();
				probe->Exiting = presence.IsExiting();
				probe->Progress = presence.Progress();
				return mocca::box();
			}
		);
		Tick();

		EXPECT_FALSE(probe->Open);
		EXPECT_FALSE(probe->Present);

		probe->SetOpen(true);
		Tick(2);
		EXPECT_TRUE(probe->Open);
		EXPECT_TRUE(probe->Present);

		probe->SetOpen(false);
		Tick();
		EXPECT_FALSE(probe->Open);
		EXPECT_TRUE(probe->Present) << "must stay present during the exit";
		EXPECT_TRUE(probe->Exiting);

		RunUntil([probe]() -> bool { return !probe->Present; }, 120);
		EXPECT_FALSE(probe->Present);
	}

	TEST_F(PopupTest, ClosingDuringTeardownDoesNotCrash)
	{
		auto h = std::make_shared<PopupHarness>();
		{
			auto* parent =
				makePopupSurface(*this, h, {.Content = popupContent(nullptr)});
			Tick();
			h->SetOpen(true);
			Tick(3);
			ASSERT_NE(h->Popup.GetSurface(), nullptr);
			(void)parent;
		}
		SUCCEED();
	}

	TEST_F(PopupTest, ContentHoverRerendersAfterSettle)
	{
		auto renders = std::make_shared<int>(0);
		auto h = std::make_shared<PopupHarness>();
		h->ContentRenders = 0;

		makePopupSurface(
			*this,
			h,
			{
				.Content = [renders]() -> mocca::Element
				{
					(*renders)++;
					auto [n, setN] = mocca::useState(0);
					auto* ref = mocca::useNode();
					return mocca::box({
						.Style =
							{
								mocca::styles::Width(mocca::styles::px(100)),
								mocca::styles::Height(mocca::styles::px(40)),
							},
						.Events =
							{
								mocca::on(
									mocca::events::PointerEnter,
									[setN](mocca::PointerEvent&) -> void
									{
										setN(
											[](int v) -> int { return v + 1; }
										);
									}
								),
							},
						.Ref = ref,
					});
				},
				.EnterDuration = 0.0F,
				.ExitDuration = 0.0F,
			}
		);
		Tick();

		h->SetOpen(true);
		Tick(3);

		auto* surface = h->Popup.GetSurface();
		ASSERT_NE(surface, nullptr);

		int before = *renders;
		InputSequence{}.Move(20, 20).Flush(*surface);
		Tick(2);

		EXPECT_GT(*renders, before)
			<< "content in the child surface must re-render on hover";
	}

	TEST_F(PopupTest, ReopenDuringExitRevivesSurface)
	{
		auto h = std::make_shared<PopupHarness>();
		int enters = 0;

		makePopupSurface(
			*this,
			h,
			{
				.Content = [&enters]() -> mocca::Element
				{
					auto* ref = mocca::useNode();
					return mocca::box({
						.Style =
							{
								mocca::styles::Width(mocca::styles::px(120)),
								mocca::styles::Height(mocca::styles::px(80)),
							},
						.Events = {mocca::on(
							mocca::events::PointerEnter,
							[&enters](mocca::PointerEvent&) -> void
							{ enters++; }
						)},
						.Ref = ref,
						.Focus = mocca::FocusMode::Tab,
					});
				},
				.AutoFocus = true,
				.EnterDuration = 0.0F,
				.ExitDuration = 0.5F,
			}
		);
		Tick();

		h->SetOpen(true);
		Tick(3);
		auto* surface = h->Popup.GetSurface();
		ASSERT_NE(surface, nullptr);
		ASSERT_EQ(surface->GetState(), mocca::SurfaceState::Alive);

		h->SetOpen(false);
		Tick(1);
		ASSERT_EQ(surface->GetState(), mocca::SurfaceState::Zombie);

		h->SetOpen(true);
		Tick(3);
		ASSERT_NE(h->Popup.GetSurface(), nullptr);
		EXPECT_EQ(h->Popup.GetSurface(), surface);
		EXPECT_EQ(
			h->Popup.GetSurface()->GetState(),
			mocca::SurfaceState::Alive
		);
		EXPECT_NE(h->Popup.GetSurface()->GetFocusedNode(), 0U);

		InputSequence{}.Move(20.0F, 60.0F).Flush(*h->Popup.GetSurface());
		Tick(1);
		EXPECT_GT(enters, 0);
	}

	TEST_F(PopupTest, ContentRefreshesWhenOwnerRerenders)
	{
		auto value = std::make_shared<int>(0);
		int renders = 0;
		std::function<void()> rerender;

		AddSurface(
			{.Width = 400, .Height = 400, .Title = "refresh"},
			[&]() -> mocca::Element
			{
				auto [n, setN] = mocca::useState(0);
				rerender = [setN]() -> void
				{ setN([](int v) -> int { return v + 1; }); };

				auto* trigger = mocca::useNode();
				mocca::behaviors::usePopup({
					.Open = true,
					.Trigger = trigger,
					.Content = [&renders, value]() -> mocca::Element
					{
						renders++;
						return mocca::box({
							.Style = {
								mocca::styles::Width(mocca::styles::px(120)),
								mocca::styles::Height(mocca::styles::px(80)),
								mocca::styles::BackgroundColor(
									*value == 0 ? mocca::Color(0x111111)
												: mocca::Color(0x222222)
								),
							},
						});
					},
					.EnterDuration = 0.0F,
					.ExitDuration = 0.0F,
				});

				return mocca::box({
					.Style =
						{
							mocca::styles::Width(mocca::styles::px(400)),
							mocca::styles::Height(mocca::styles::px(400)),
						},
					.Children = {mocca::box({
						.Style =
							{
								mocca::styles::Width(mocca::styles::px(80)),
								mocca::styles::Height(mocca::styles::px(24)),
							},
						.Ref = trigger,
					})},
				});
			}
		);
		Tick(200);

		int before = renders;
		*value = 1;
		rerender();
		Tick(3);

		EXPECT_GT(renders, before);
	}
}
