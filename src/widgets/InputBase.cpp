#include "widgets/InputBase.h"
#include "behaviors/CaretBlink.h"
#include "core/Hooks.h"
#include "style/StyleBuilder.h"
#include "style/StyleHelpers.h"
#include "utils/Color.h"

namespace mocca::widgets
{
	auto InputBase_t::PartsOf(
		const behaviors::input::EditableTextView& view,
		bool caretVisible,
		const styles::StyleList& selection,
		const styles::StyleList& caret,
		const styles::StyleList& comp
	) -> std::vector<Part>
	{
		std::vector<Part> parts;

		if (view.SelectionStart != view.SelectionEnd)
		{
			parts.push_back(partRange(
				"selection",
				{.Start = view.SelectionStart, .End = view.SelectionEnd},
				styles::StyleList{
					styles::BackgroundColor(Color(61, 122, 255, 64))
				} + selection,
				PartLayer::Behind
			));
		}

		if (view.Composing && view.CompositionStart != view.CompositionEnd)
		{
			parts.push_back(partRange(
				"composition",
				{.Start = view.CompositionStart, .End = view.CompositionEnd},
				styles::StyleList{
					styles::BackgroundColor(Color(61, 122, 255, 48))
				} + comp,
				PartLayer::Behind
			));
		}

		if (caretVisible)
		{
			parts.push_back(partCaret(
				"caret",
				view.Caret.Offset,
				styles::StyleList{
					styles::BackgroundColor(colors::Text),
					styles::Width(styles::px(1)),
				} + caret,
				view.Caret.Affinity
			));
		}

		return parts;
	}

	auto InputBase_t::_render(const InputBaseProps& props) const -> Element
	{
		auto* hostRef = useNode();
		auto* host = props.Ref != nullptr ? props.Ref : hostRef;
		auto* textRef = useNode();

		behaviors::input::EditableTextOptions options{
			.Ref = host,
			.TextRef = textRef,
			.Value = props.Value,
			.DefaultValue = props.DefaultValue,
			.Multiline = props.Multiline,
			.ReadOnly = props.ReadOnly,
			.Disabled = props.Disabled,
			.MaxGraphemes = props.MaxGraphemes,
			.Obscure = props.Obscure,
		};

		auto state = behaviors::input::useEditableText(options);
		behaviors::input::EditableController::Access::Bind(
			props.Controller,
			behaviors::input::EditableController::Access::HandleOf(
				state.Controller
			)
		);

		bool caretVisible = behaviors::useCaretBlink({
			.Enabled = props.Blink,
			.Focused = state.View.Focused,
			.Composing = state.View.Composing,
			.PeriodMs = props.BlinkPeriodMs,
			.Activity = state.View.Activity,
		});

		EventView events = state.Events;
		events.Merge(props.Events);

		if (props.OnValueChange)
		{
			auto callback = props.OnValueChange;
			events.Add(
				on(behaviors::input::events::Input,
				   [callback](behaviors::input::InputEvent& ev) -> void
				   { callback(ev.Value); })
			);
		}

		host->SetState(ElementState::Disabled, props.Disabled);

		auto textElement = mocca::text({
			.Style =
				{
					styles::FlexShrink(0.0F),
					styles::MinHeight(styles::em(1.2F)),
				},
			.Content = state.View.Display,
			.Parts = PartsOf(
				state.View,
				caretVisible,
				props.SelectionStyle,
				props.CaretStyle,
				props.CompositionStyle
			),
			.Ref = textRef,
		});

		std::vector<Element> row;
		row.push_back(std::move(textElement));

		for (const auto& child : props.Children)
		{
			row.push_back(child);
		}

		if (!props.Placeholder.empty() && state.View.Empty &&
			!state.View.Composing)
		{
			row.push_back(
				mocca::box({
					.Style =
						{
							styles::Position(styles::PositionType::Absolute),
							styles::Top(styles::px(0)),
							styles::Left(styles::px(0)),
							styles::Height(styles::percent(100)),
							styles::FlexDirection(styles::FlexDirections::Row),
							styles::AlignItems(styles::Alignment::Center),
							styles::PointerEvents(
								styles::PointerEventsType::None
							),
						},
					.Children = {
						text({
							.Style = {styles::TextColor(Color(120, 120, 120))},
							.Content = props.Placeholder,
						}),
					},
				})
			);
		}

		return mocca::box({
			.A11y = props.A11y != nullptr
						? props.A11y
						: a11y({
							  .Role = props.Multiline
										  ? aria::Role::MultilineTextInput
										  : aria::Role::TextInput,
							  .Value = state.Value,
							  .Placeholder = props.Placeholder,
							  .Disabled = props.Disabled,
							  .ReadOnly = props.ReadOnly,
						  }),
			.Style =
				{
					styles::Position(styles::PositionType::Relative),
					styles::FlexDirection(styles::FlexDirections::Row),
					styles::AlignItems(styles::Alignment::Center),
					styles::Overflow(styles::OverflowType::Scroll),
					styles::CursorShape(
						props.Disabled ? CursorShapeType::NotAllowed
									   : CursorShapeType::Text
					),
				},
			.Events = std::move(events),
			.Children = std::move(row),
			.Ref = host,
			.Focus = props.Disabled ? FocusMode::None : FocusMode::Tab,
		});
	}
}
