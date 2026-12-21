#include "widgets/ScrollArea.h"
#include "behaviors/Gesture.h"
#include "behaviors/Primitive.h"
#include "core/Context.h"
#include "core/HookFrame.h"
#include "core/HookStore.h"
#include "core/Hooks.h"
#include "core/Node.h"
#include "core/Timer.h"
#include "input/Scroll.h"
#include "style/StyleBuilder.h"
#include "style/StyleHelpers.h"
#include "utils/Color.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <utility>

namespace mocca::widgets
{
	constexpr float ThumbMinLength = 24.0F;
	constexpr float ScrollbarThickness = 8.0F;
	constexpr float ScrollbarInset = 2.0F;
	constexpr float ThumbEpsilon = 0.5F;
	constexpr float KeyScrollStep = 40.0F;
	constexpr float PageScrollShare = 0.85F;

	struct ScrollAreaState : behaviors::Primitive
	{
		ScrollAreaType Type = ScrollAreaType::Hover;
		float HideDelay = 600.0F;

		bool Hovering = false;
		bool Scrolling = false;
		bool Dragging = false;

		ScrollbarOrientation Orientation = ScrollbarOrientation::Vertical;
		NodeRef* Viewport = nullptr;

		TimerId HideTimer = 0;

		std::weak_ptr<ScrollAreaState> Weak;

		std::function<void(bool)> SetHovering;
		std::function<void(bool)> SetScrolling;
		std::function<void(bool)> SetDragging;
	};

	struct TouchScrollState
	{
	public:
		mocca::detail::HookStore* Store = nullptr;
		mocca::detail::NodeId Id = 0;
		std::uint32_t AnimHook = 0;
		std::uint64_t AnimEpoch = 0;
		bool Animating = false;
		Vector2 Base{};
		Vector2 Target{};
	};

	auto stateKey() -> const behaviors::PrimitiveKey<ScrollAreaState>&
	{
		static behaviors::PrimitiveKey<ScrollAreaState> key{"scroll-area"};
		return key;
	}

	auto measure(const ScrollAreaState* st) -> ScrollEvent
	{
		ScrollEvent m{};
		if (st == nullptr || st->Viewport == nullptr || !st->Viewport->Valid())
		{
			return m;
		}

		Vector2 offset = st->Viewport->ScrollOffset();
		Vector2 extent = st->Viewport->ScrollExtent();
		Rectangle rect = st->Viewport->Rect();

		m.OffsetX = offset.X;
		m.OffsetY = offset.Y;
		m.MaxX = extent.X;
		m.MaxY = extent.Y;
		m.ViewportWidth = rect.Width;
		m.ViewportHeight = rect.Height;
		m.ContentWidth = rect.Width + extent.X;
		m.ContentHeight = rect.Height + extent.Y;

		return m;
	}

	struct ThumbGeometry
	{
		float Length = 0.0F;
		float Offset = 0.0F;
		float Track = 0.0F;
		float Max = 0.0F;

		auto operator==(const ThumbGeometry&) const -> bool = default;
	};

	auto geometryFor(const ScrollEvent& m, ScrollbarOrientation orientation)
		-> ThumbGeometry
	{
		bool vertical = orientation == ScrollbarOrientation::Vertical;

		ThumbGeometry g{};
		g.Track = std::max(
			0.0F,
			(vertical ? m.ViewportHeight : m.ViewportWidth) -
				(ScrollbarInset * 2.0F)
		);

		float view = g.Track;
		float content = vertical ? m.ContentHeight : m.ContentWidth;
		g.Max = vertical ? m.MaxY : m.MaxX;

		if (g.Track <= 0.0F || content <= view + ThumbEpsilon ||
			g.Max <= ThumbEpsilon)
		{
			return g;
		}

		g.Length = std::clamp(
			g.Track * (view / content),
			std::min(ThumbMinLength, g.Track),
			g.Track
		);

		float travel = g.Track - g.Length;
		float offset = vertical ? m.OffsetY : m.OffsetX;

		if (travel > 0.0F)
		{
			g.Offset = travel * std::clamp(offset / g.Max, 0.0F, 1.0F);
		}

		return g;
	}

	auto geometryDiffers(const ThumbGeometry& a, const ThumbGeometry& b) -> bool
	{
		return std::abs(a.Length - b.Length) > ThumbEpsilon ||
			   std::abs(a.Offset - b.Offset) > ThumbEpsilon ||
			   std::abs(a.Track - b.Track) > ThumbEpsilon ||
			   std::abs(a.Max - b.Max) > ThumbEpsilon;
	}

	auto
	shouldShow(ScrollAreaType type, bool overflow, const ScrollAreaState& st)
		-> bool
	{
		bool busy = st.Scrolling || st.Dragging;

		switch (type)
		{
		case ScrollAreaType::Always:
			return true;
		case ScrollAreaType::Auto:
			return overflow;
		case ScrollAreaType::Scroll:
			return busy;
		case ScrollAreaType::Hover:
			return busy || (st.Hovering && overflow);
		}

		return false;
	}

	struct BarSnapshot
	{
		bool Visible = false;
		bool Overflow = false;

		auto operator==(const BarSnapshot&) const -> bool = default;
	};

	auto measureBar(const ScrollAreaState* st, ScrollbarOrientation orientation)
		-> BarSnapshot
	{
		ScrollEvent m = measure(st);
		bool vertical = orientation == ScrollbarOrientation::Vertical;
		bool overflow = vertical ? m.OverflowY() : m.OverflowX();

		return {
			.Visible = st != nullptr ? shouldShow(st->Type, overflow, *st)
									 : overflow,
			.Overflow = overflow,
		};
	}

	auto trackColor() -> Color
	{
		return {255, 255, 255, 12};
	}

	auto thumbColor() -> Color
	{
		return {255, 255, 255, 64};
	}

	auto thumbActiveColor() -> Color
	{
		return {255, 255, 255, 128};
	}

	auto ScrollArea_t::_render(const ScrollAreaProps& props) const -> Element
	{
		using namespace styles;

		auto handle = behaviors::useProvidePrimitive(
			stateKey(),
			[]() -> std::shared_ptr<ScrollAreaState>
			{ return std::make_shared<ScrollAreaState>(); }
		);

		auto* st = handle.Instance();
		const auto& shared = handle.Shared();

		st->Type = props.Type;
		st->HideDelay = props.ScrollHideDelay;
		st->Weak = shared;

		st->SetHovering = [st](bool on) -> void
		{
			if (st->Hovering == on)
			{
				return;
			}

			st->Hovering = on;
			st->Notify();
		};

		st->SetScrolling = [st](bool on) -> void
		{
			bool changed = st->Scrolling != on;
			st->Scrolling = on;

			if (st->HideTimer != 0)
			{
				mocca::clearTimer(st->HideTimer);
				st->HideTimer = 0;
			}

			if (on && st->HideDelay > 0.0F)
			{
				if (auto self = st->Weak.lock())
				{
					st->HideTimer = mocca::setTimeout(
						static_cast<double>(st->HideDelay),
						[self]() -> void
						{
							self->HideTimer = 0;
							self->Scrolling = false;
							self->Notify();
						}
					);
				}
			}

			if (changed)
			{
				st->Notify();
			}
		};

		st->SetDragging = [st](bool on) -> void
		{
			st->Dragging = on;

			if (on && st->SetScrolling)
			{
				st->SetScrolling(true);
				return;
			}

			st->Notify();
		};

		useEffect(
			[shared]() -> auto
			{
				return [shared]() -> void
				{
					if (shared->HideTimer != 0)
					{
						mocca::clearTimer(shared->HideTimer);
						shared->HideTimer = 0;
					}
				};
			},
			deps()
		);

		auto* hookNode = useNode();
		auto* node = props.Ref != nullptr ? props.Ref : hookNode;

		EventView events{
			on(events::PointerEnter,
			   [st](PointerEvent&) -> void
			   {
				   if (st->SetHovering)
				   {
					   st->SetHovering(true);
				   }
			   }),
			on(events::PointerLeave,
			   [st](PointerEvent&) -> void
			   {
				   if (st->SetHovering)
				   {
					   st->SetHovering(false);
				   }
			   }),
		};

		return box({
			.A11y = props.A11y,
			.Style =
				{
					Position(PositionType::Relative),
					FlexDirection(FlexDirections::Column),
					AlignItems(Alignment::Stretch),
					FlexShrink(0.0F),
				},
			.Events = std::move(events),
			.Children = props.Children,
			.Ref = node,
		});
	}

	auto ScrollArea_t::Viewport_t::_render(
		const ChildComponentProps& props
	) const -> Element
	{
		using namespace styles;

		auto* st = behaviors::usePrimitiveNoSubscribe(stateKey());
		auto* hookNode = useNode();
		auto* node = props.Ref != nullptr ? props.Ref : hookNode;

		if (st != nullptr)
		{
			st->Viewport = node;
		}

		auto scrollBy = [st](float dx, float dy) -> void
		{
			if (st == nullptr || st->Viewport == nullptr)
			{
				return;
			}

			st->Viewport->ScrollBy({.X = dx, .Y = dy});
			if (st->SetScrolling)
			{
				st->SetScrolling(true);
			}
		};

		auto touchSlot = useRef<std::shared_ptr<TouchScrollState>>();
		if (!*touchSlot)
		{
			*touchSlot = std::make_shared<TouchScrollState>();
		}
		auto touch = *touchSlot;
		auto& frame = mocca::detail::currentFrame();
		touch->Store = frame.Store;
		touch->Id = frame.Component;
		touch->AnimHook = frame.NextHook++;

		auto scrollTo = [st](Vector2 target) -> void
		{
			if (st == nullptr || st->Viewport == nullptr)
			{
				return;
			}
			auto* ctx = useContext();
			auto* scrollNode = ctx != nullptr
								   ? ctx->FindNodeById(st->Viewport->Id())
								   : nullptr;
			if (scrollNode != nullptr && scrollNode->Surface != nullptr)
			{
				::mocca::detail::applyScroll(
					scrollNode,
					scrollNode->Surface,
					target,
					ScrollSource::Drag
				);
			}
			else
			{
				st->Viewport->ScrollTo(target);
			}
		};

		auto startFling = [touch, st, scrollTo](Vector2 velocity) -> void
		{
			Vector2 scrollVelocity{
				.X = -velocity.X,
				.Y = -velocity.Y,
			};
			if (scrollVelocity.Length() < 20.0F || touch->Store == nullptr)
			{
				return;
			}

			constexpr float Friction = 4.5F;
			std::uint64_t epoch = ++touch->AnimEpoch;
			touch->Animating = true;
			std::weak_ptr<TouchScrollState> weak = touch;
			touch->Store->PushAnimation(
				touch->Id,
				touch->AnimHook,
				[weak, epoch, st, scrollTo, scrollVelocity](double dt) mutable
					-> bool
				{
					auto state = weak.lock();
					if (!state || state->AnimEpoch != epoch)
					{
						return false;
					}
					if (st == nullptr || st->Viewport == nullptr)
					{
						state->Animating = false;
						return false;
					}

					float step = std::max(0.0F, static_cast<float>(dt));
					float decay = std::exp(-Friction * step);
					float factor = Friction > 0.0F ? (1.0F - decay) / Friction
												   : step;
					Vector2 current = st->Viewport->ScrollOffset();
					Vector2 max = st->Viewport->ScrollExtent();
					Vector2 next{
						.X = std::clamp(
							current.X + (scrollVelocity.X * factor),
							0.0F,
							max.X
						),
						.Y = std::clamp(
							current.Y + (scrollVelocity.Y * factor),
							0.0F,
							max.Y
						),
					};
					scrollVelocity.X *= decay;
					scrollVelocity.Y *= decay;
					if (next.X <= 0.0F || next.X >= max.X)
					{
						scrollVelocity.X = 0.0F;
					}
					if (next.Y <= 0.0F || next.Y >= max.Y)
					{
						scrollVelocity.Y = 0.0F;
					}

					scrollTo(next);
					if (scrollVelocity.Length() < 8.0F)
					{
						state->Animating = false;
						return false;
					}
					return true;
				}
			);
		};

		behaviors::PanOptions panOptions;
		panOptions.Ref = node;
		panOptions.Threshold = 8.0F;
		panOptions.TouchOnly = true;
		panOptions.LockAxis = true;
		panOptions.Momentum = false;
		panOptions.CaptureOnDown = false;
		panOptions.OnStart = [touch, st]() -> void
		{
			touch->AnimEpoch++;
			touch->Animating = false;
			touch->Base = st != nullptr && st->Viewport != nullptr
							  ? st->Viewport->ScrollOffset()
							  : Vector2{};
			touch->Target = touch->Base;
			if (st != nullptr && st->SetScrolling)
			{
				st->SetScrolling(true);
			}
		};
		panOptions.OnMove =
			[touch, scrollTo](const Vector2&, const Vector2& delta) -> void
		{
			touch->Target.X -= delta.X;
			touch->Target.Y -= delta.Y;
			scrollTo(touch->Target);
		};
		panOptions.OnEnd =
			[touch, startFling](const Vector2&, const Vector2& velocity) -> void
		{
			touch->Animating = false;
			startFling(velocity);
		};
		auto pan = behaviors::usePan(panOptions);

		EventView events{
			on(events::Scroll,
			   [st](ScrollEvent& ev) -> void
			   {
				   if (st == nullptr)
				   {
					   return;
				   }

				   st->Notify();

				   if (st->SetScrolling != nullptr &&
					   (ev.Source == ScrollSource::Wheel ||
						ev.Source == ScrollSource::Keyboard ||
						ev.Source == ScrollSource::Drag ||
						ev.Source == ScrollSource::Track))
				   {
					   st->SetScrolling(true);
				   }
			   }),
			on(events::KeyDown,
			   [scrollBy](KeyEvent& ev) -> void
			   {
				   float dx = 0.0F;
				   float dy = 0.0F;

				   switch (ev.Code)
				   {
				   case KeyCode::Up:
					   dy = -KeyScrollStep;
					   break;
				   case KeyCode::Down:
					   dy = KeyScrollStep;
					   break;
				   case KeyCode::Left:
					   dx = -KeyScrollStep;
					   break;
				   case KeyCode::Right:
					   dx = KeyScrollStep;
					   break;
				   case KeyCode::PageUp:
					   dy = -KeyScrollStep * 8.0F;
					   break;
				   case KeyCode::PageDown:
					   dy = KeyScrollStep * 8.0F;
					   break;
				   case KeyCode::Home:
					   dy = -1.0e7F;
					   break;
				   case KeyCode::End:
					   dy = 1.0e7F;
					   break;
				   default:
					   return;
				   }

				   scrollBy(dx, dy);
				   ev.PreventDefault = true;
				   ev.StopPropagation = true;
			   }),
		};
		events.Merge(pan.Events);

		return box({
			.A11y = props.A11y,
			.Style =
				{
					Width(percent(100)),
					Height(percent(100)),
					FlexGrow(1.0F),
					FlexShrink(1.0F),
					MinWidth(px(0)),
					MinHeight(px(0)),
					Overflow(OverflowType::Scroll),
				},
			.Events = std::move(events),
			.Children = props.Children,
			.Ref = node,
			.Focus = FocusMode::Tab,
		});
	}

	auto ScrollArea_t::Content_t::_render(
		const ChildComponentProps& props
	) const -> Element
	{
		using namespace styles;

		auto* hookNode = useNode();
		auto* node = props.Ref != nullptr ? props.Ref : hookNode;

		return box({
			.A11y = props.A11y,
			.Style =
				{
					Width(percent(100)),
					FlexDirection(FlexDirections::Column),
					AlignItems(Alignment::Stretch),
					AlignSelf(Alignment::FlexStart),
					FlexShrink(0.0F),
				},
			.Children = props.Children,
			.Ref = node,
		});
	}

	auto ScrollArea_t::Scrollbar_t::_render(const ScrollbarProps& props) const
		-> Element
	{
		using namespace styles;

		auto* st = behaviors::usePrimitive(stateKey());
		auto* hookNode = useNode();
		auto* node = props.Ref != nullptr ? props.Ref : hookNode;

		ScrollbarOrientation orientation = props.Orientation;
		bool vertical = orientation == ScrollbarOrientation::Vertical;

		if (st != nullptr)
		{
			st->Orientation = orientation;
		}

		auto [bar, setBar] = useState<BarSnapshot>({});
		BarSnapshot live = measureBar(st, orientation);

		useLayoutEffect(
			[setBar, st, orientation, bar]() -> void
			{
				BarSnapshot fresh = measureBar(st, orientation);
				if (!(fresh == bar))
				{
					setBar(fresh);
				}
			}
		);

		bool visible = live.Visible;

		auto page = [st, vertical, node](PointerEvent& ev) -> void
		{
			if (st == nullptr || st->Viewport == nullptr || ev.Button != 0 ||
				!node->Valid())
			{
				return;
			}

			ScrollEvent metrics = measure(st);
			ThumbGeometry g = geometryFor(
				metrics,
				vertical ? ScrollbarOrientation::Vertical
						 : ScrollbarOrientation::Horizontal
			);

			if (g.Length <= 0.0F)
			{
				return;
			}

			Rectangle rect = node->Rect();
			float local = vertical ? (ev.Y - rect.Y) : (ev.X - rect.X);
			float view = vertical ? metrics.ViewportHeight
								  : metrics.ViewportWidth;
			float travel = g.Track - g.Length;
			if (travel <= 0.0F || view <= 0.0F)
			{
				return;
			}

			float amount = ev.Mods.Alt
							   ? ((local - (g.Length * 0.5F)) - g.Offset) *
									 (g.Max / travel)
							   : (local < g.Offset ? -1.0F : 1.0F) * view *
									 PageScrollShare;
			st->Viewport->ScrollBy(
				vertical ? Vector2{.X = 0.0F, .Y = amount}
						 : Vector2{.X = amount, .Y = 0.0F}
			);

			if (st->SetScrolling)
			{
				st->SetScrolling(true);
			}

			ev.PreventDefault = true;
			ev.StopPropagation = true;
		};

		StyleList style{
			Position(PositionType::Absolute),
			Opacity(visible ? 1.0F : 0.0F),
			PointerEvents(
				visible ? PointerEventsType::Auto : PointerEventsType::None
			),
			BackgroundColor(trackColor()),
			BorderRadius(px(ScrollbarThickness * 0.5F)),
			Transition(StyleProperty::Opacity, anim::presets::springs::Smooth),
		};

		style.Add(
			vertical ? StyleList{
						   Top(px(ScrollbarInset)),
						   Right(px(ScrollbarInset)),
						   Bottom(px(ScrollbarInset)),
						   Width(px(ScrollbarThickness)),
					   }
					 : StyleList{
						   Left(px(ScrollbarInset)),
						   Right(px(ScrollbarInset)),
						   Bottom(px(ScrollbarInset)),
						   Height(px(ScrollbarThickness)),
					   }
		);

		EventView events{
			on(events::PointerDown, page),
		};

		return box({
			.A11y = props.A11y,
			.Style = std::move(style),
			.Events = std::move(events),
			.Children = props.Children,
			.Ref = node,
		});
	}

	auto ScrollArea_t::Thumb_t::_render(const BaseComponentProps& props) const
		-> Element
	{
		using namespace styles;

		auto* st = behaviors::usePrimitive(stateKey());
		auto* hookNode = useNode();
		auto* node = props.Ref != nullptr ? props.Ref : hookNode;

		ScrollbarOrientation orientation = st != nullptr
											   ? st->Orientation
											   : ScrollbarOrientation::Vertical;
		bool vertical = orientation == ScrollbarOrientation::Vertical;

		ThumbGeometry geo = geometryFor(measure(st), orientation);

		auto [sync, setSync] = useState<std::uint32_t>(0);
		auto [dragging, setDragging] = useState(false);

		useLayoutEffect(
			[setSync, sync, st, orientation, geo]() -> void
			{
				ThumbGeometry fresh = geometryFor(measure(st), orientation);
				if (geometryDiffers(fresh, geo))
				{
					setSync(sync + 1U);
				}
			}
		);

		behaviors::PanOptions panOptions;
		panOptions.Ref = node;
		panOptions.Threshold = 0.0F;
		panOptions.Axis = vertical ? behaviors::DragAxis::Vertical
								   : behaviors::DragAxis::Horizontal;
		panOptions.Momentum = false;
		panOptions.StopOnDown = true;
		panOptions.OnStart = [st, setDragging]() -> void
		{
			setDragging(true);
			if (st != nullptr && st->SetDragging)
			{
				st->SetDragging(true);
			}
		};
		panOptions.OnMove =
			[st, vertical](const Vector2&, const Vector2& delta) -> void
		{
			if (st == nullptr || st->Viewport == nullptr)
			{
				return;
			}

			ScrollbarOrientation orientation =
				vertical ? ScrollbarOrientation::Vertical
						 : ScrollbarOrientation::Horizontal;
			ThumbGeometry g = geometryFor(measure(st), orientation);
			float travel = g.Track - g.Length;
			if (g.Max <= 0.0F || travel <= 0.0F)
			{
				return;
			}

			float perPixel = g.Max / travel;
			float pixelDelta = vertical ? delta.Y : delta.X;
			Vector2 current = st->Viewport->ScrollOffset();
			float offset = (vertical ? current.Y : current.X) +
						   (pixelDelta * perPixel);
			st->Viewport->ScrollTo(
				vertical ? Vector2{
								.X = current.X,
								.Y = offset,
							}
						 : Vector2{
								.X = offset,
								.Y = current.Y,
							}
			);
		};
		panOptions.OnEnd = [st,
							setDragging](const Vector2&, const Vector2&) -> void
		{
			setDragging(false);
			if (st != nullptr && st->SetDragging)
			{
				st->SetDragging(false);
			}
		};
		auto thumbPan = behaviors::usePan(panOptions);

		StyleList style{
			Position(PositionType::Absolute),
			BackgroundColor(dragging ? thumbActiveColor() : thumbColor()),
			BorderRadius(px(ScrollbarThickness * 0.5F)),
			Transition(
				StyleProperty::BackgroundColor,
				anim::presets::springs::Smooth
			),
		};

		if (geo.Length <= ThumbEpsilon)
		{
			style.Add(Display(DisplayType::None));
		}
		else if (vertical)
		{
			style.Add(
				StyleList{
					Top(px(geo.Offset)),
					Height(px(geo.Length)),
					Left(px(0)),
					Right(px(0)),
				}
			);
		}
		else
		{
			style.Add(
				StyleList{
					Left(px(geo.Offset)),
					Width(px(geo.Length)),
					Top(px(0)),
					Bottom(px(0)),
				}
			);
		}

		return box({
			.A11y = props.A11y,
			.Style = std::move(style),
			.Events = std::move(thumbPan.Events),
			.Ref = node,
		});
	}
}
