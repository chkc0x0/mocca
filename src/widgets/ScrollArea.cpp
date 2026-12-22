#include "widgets/ScrollArea.h"
#include "behaviors/Gesture.h"
#include "behaviors/Scroll.h"
#include "behaviors/Primitive.h"
#include "core/Hooks.h"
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

		std::uint64_t Revision = 0;

		NodeRef* Viewport = nullptr;

		TimerId HideTimer = 0;

		std::weak_ptr<ScrollAreaState> Weak;

		std::function<void(bool)> SetHovering;
		std::function<void(bool)> SetScrolling;
		std::function<void(bool)> SetDragging;
	};

	auto stateKey() -> const behaviors::PrimitiveKey<ScrollAreaState>&
	{
		static behaviors::PrimitiveKey<ScrollAreaState> key{"scroll-area"};
		return key;
	}

	struct ScrollbarContext : behaviors::Primitive
	{
		ScrollbarOrientation Orientation = ScrollbarOrientation::Vertical;
	};

	auto barKey() -> const behaviors::PrimitiveKey<ScrollbarContext>&
	{
		static behaviors::PrimitiveKey<ScrollbarContext> key{"scroll-bar"};
		return key;
	}

	auto isUserScrollSource(ScrollSource source) -> bool
	{
		switch (source)
		{
		case ScrollSource::Wheel:
		case ScrollSource::Keyboard:
		case ScrollSource::Drag:
		case ScrollSource::Track:
			return true;
		default:
			return false;
		}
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

	auto pageScrollAmount(
		const ScrollEvent& metrics,
		const ThumbGeometry& g,
		bool vertical,
		const PointerEvent& ev,
		const Rectangle& barRect
	) -> std::optional<float>
	{
		float local = vertical ? (ev.Y - barRect.Y) : (ev.X - barRect.X);
		float view = vertical ? metrics.ViewportHeight : metrics.ViewportWidth;
		float travel = g.Track - g.Length;

		if (travel <= 0.0F || view <= 0.0F)
		{
			return std::nullopt;
		}

		if (ev.Mods.Alt)
		{
			return ((local - (g.Length * 0.5F)) - g.Offset) * (g.Max / travel);
		}

		return (local < g.Offset ? -1.0F : 1.0F) * view * PageScrollShare;
	}

	void pageScrollbar(
		ScrollAreaState* st,
		bool vertical,
		NodeRef* node,
		PointerEvent& ev
	)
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

		auto amount = pageScrollAmount(metrics, g, vertical, ev, node->Rect());
		if (!amount.has_value())
		{
			return;
		}

		st->Viewport->ScrollBy(
			vertical ? Vector2{.X = 0.0F, .Y = *amount}
					 : Vector2{.X = *amount, .Y = 0.0F}
		);

		if (st->SetScrolling)
		{
			st->SetScrolling(true);
		}

		ev.PreventDefault = true;
		ev.StopPropagation = true;
	}

	void dragThumb(ScrollAreaState* st, bool vertical, const Vector2& delta)
	{
		if (st == nullptr || st->Viewport == nullptr)
		{
			return;
		}

		ThumbGeometry g = geometryFor(
			measure(st),
			vertical ? ScrollbarOrientation::Vertical
					 : ScrollbarOrientation::Horizontal
		);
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
	}

	void setThumbDragging(
		ScrollAreaState* st,
		const std::function<void(bool)>& setDragging,
		bool dragging
	)
	{
		setDragging(dragging);

		if (st != nullptr && st->SetDragging)
		{
			st->SetDragging(dragging);
		}
	}

	auto thumbStyle(bool dragging, const ThumbGeometry& geo, bool vertical)
		-> styles::StyleList
	{
		using namespace styles;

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
			return style;
		}

		if (vertical)
		{
			style.Add(
				StyleList{
					Top(px(geo.Offset)),
					Height(px(geo.Length)),
					Left(px(0)),
					Right(px(0)),
				}
			);
			return style;
		}

		style.Add(
			StyleList{
				Left(px(geo.Offset)),
				Width(px(geo.Length)),
				Top(px(0)),
				Bottom(px(0)),
			}
		);
		return style;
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
			st->Revision++;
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
				st->Revision++;
				st->Notify();
			}
		};

		st->SetDragging = [st](bool on) -> void
		{
			st->Dragging = on;
			st->Revision++;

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

		auto markScrolling = [st]() -> void
		{
			if (st != nullptr && st->SetScrolling)
			{
				st->SetScrolling(true);
			}
		};

		auto scrollBy = [st, markScrolling](float dx, float dy) -> void
		{
			if (st == nullptr || st->Viewport == nullptr)
			{
				return;
			}

			st->Viewport->ScrollBy({.X = dx, .Y = dy});
			markScrolling();
		};

		auto gesture = behaviors::useScrollGesture({
			.Ref = node,
			.OnScrollStart = markScrolling,
		});

		EventView events{
			on(events::Scroll,
			   [st, markScrolling](ScrollEvent& ev) -> void
			   {
				   if (st == nullptr)
				   {
					   return;
				   }

				   st->Revision++;
				   st->Notify();

				   if (isUserScrollSource(ev.Source))
				   {
					   markScrolling();
				   }
			   }),
			on(events::KeyDown,
			   [scrollBy](KeyEvent& ev) -> void
			   {
				   auto delta =
					   ::mocca::detail::scrollKeyDelta(ev.Code, KeyScrollStep);
				   if (!delta.has_value())
				   {
					   return;
				   }

				   scrollBy(delta->X, delta->Y);
				   ev.PreventDefault = true;
				   ev.StopPropagation = true;
			   }),
		};
		events.Merge(gesture.Events);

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

		auto barHandle = behaviors::useProvidePrimitive(
			barKey(),
			[]() -> std::shared_ptr<ScrollbarContext>
			{ return std::make_shared<ScrollbarContext>(); }
		);

		auto* hookNode = useNode();
		auto* node = props.Ref != nullptr ? props.Ref : hookNode;

		ScrollbarOrientation orientation = props.Orientation;
		bool vertical = orientation == ScrollbarOrientation::Vertical;

		if (auto* barState = barHandle.Instance(); barState != nullptr)
		{
			barState->Orientation = orientation;
		}

		std::uint64_t revision = st != nullptr ? st->Revision : 0U;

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
			},
			deps(revision, orientation)
		);

		bool visible = live.Visible;

		StyleList style{
			Position(PositionType::Absolute),
			Opacity(visible ? 1.0F : 0.0F),
			PointerEvents(
				visible ? PointerEventsType::WheelPass : PointerEventsType::None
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
			on(events::PointerDown,
			   [st, vertical, node](PointerEvent& ev) -> void
			   { pageScrollbar(st, vertical, node, ev); }),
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
		auto* barState = behaviors::usePrimitive(barKey());
		auto* hookNode = useNode();
		auto* node = props.Ref != nullptr ? props.Ref : hookNode;

		ScrollbarOrientation orientation = barState != nullptr
											   ? barState->Orientation
											   : ScrollbarOrientation::Vertical;
		bool vertical = orientation == ScrollbarOrientation::Vertical;

		std::uint64_t revision = st != nullptr ? st->Revision : 0U;

		ThumbGeometry geo = geometryFor(measure(st), orientation);

		auto [rendered, setRendered] = useState<ThumbGeometry>(geo);
		auto [dragging, setDragging] = useState(false);

		useLayoutEffect(
			[setRendered, st, orientation, rendered]() -> void
			{
				ThumbGeometry fresh = geometryFor(measure(st), orientation);
				if (geometryDiffers(fresh, rendered))
				{
					setRendered(fresh);
				}
			},
			deps(revision, orientation)
		);

		behaviors::PanOptions panOptions;
		panOptions.Ref = node;
		panOptions.Threshold = 0.0F;
		panOptions.Axis = vertical ? behaviors::DragAxis::Vertical
								   : behaviors::DragAxis::Horizontal;
		panOptions.Momentum = false;
		panOptions.StopOnDown = true;
		panOptions.OnStart = [st, setDragging]() -> void
		{ setThumbDragging(st, setDragging, true); };
		panOptions.OnMove =
			[st, vertical](const Vector2&, const Vector2& delta) -> void
		{ dragThumb(st, vertical, delta); };
		panOptions.OnEnd = [st,
							setDragging](const Vector2&, const Vector2&) -> void
		{ setThumbDragging(st, setDragging, false); };
		auto thumbPan = behaviors::usePan(panOptions);

		StyleList style = thumbStyle(dragging, geo, vertical);

		return box({
			.A11y = props.A11y,
			.Style = std::move(style),
			.Events = std::move(thumbPan.Events),
			.Ref = node,
		});
	}
}
