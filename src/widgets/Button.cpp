#include "widgets/Button.h"
#include "anim/Curve.h"
#include "core/Hooks.h"
#include "style/StyleBuilder.h"
#include "style/StyleHelpers.h"
#include "style/StyleList.h"
#include "utils/Color.h"
#include "widgets/ComponentTypes.h"
#include <utility>

namespace mocca::widgets
{
	auto Button_t::_render(const ButtonProps& props) const -> Element
	{
		auto* hookNode = useNode();
		auto* node = props.Ref != nullptr ? props.Ref : hookNode;

		auto press = usePress(
			{.Ref = node, .Disabled = props.Disabled, .OnPress = props.OnPress}
		);

		styles::StyleList base = {
			styles::AlignSelf(styles::Alignment::FlexStart),
			styles::CursorShape(
				props.Disabled ? CursorShapeType::NotAllowed
							   : CursorShapeType::Pointer
			)
		};

		{
			Color bg;
			Color fg = Color(250, 250, 250);

			if (!props.Disabled)
			{
				bg = Color(237, 237, 237);
				fg = Color(23, 23, 23);
			}
			else
			{
				bg = Color(127, 127, 127);
				fg = Color(24, 24, 24);
			}

			base += {
				styles::Padding(styles::px(8), styles::px(16)),
				styles::TextColor(fg),
				styles::BackgroundColor(bg),
				styles::BorderRadius(styles::px(10)),
				styles::Transition(0.45F, anim::presets::cubic::OutQuint),
				styles::Border(styles::px(2)),
				styles::Transition(
					styles::StyleProperty::Scale,
					0.16F,
					anim::presets::cubic::Press
				)
			};

			base.AddIf(
				press.State.Hovered,
				{styles::BackgroundColor(bg.Darkened(0.1))}
			);

			node->SetState(ElementState::Disabled, props.Disabled);

			base.AddIf(
				node->IsFocusVisible(),
				{
					styles::OutlineColor(Color(0x5c8bff)),
					styles::OutlineWidth(styles::px(2)),
					styles::OutlineOffset(styles::px(2)),
				}
			);

			base.AddIf(press.State.Pressed, {styles::Scale(0.97F)});
		}

		return box({
			.A11y = props.A11y != nullptr ? props.A11y
										  : a11y({
												.Role = aria::Role::Button,
												.Disabled = props.Disabled,
											}),
			.Style = base,
			.Events = std::move(press.Events),
			.Children = props.Children,
			.Ref = node,
			.Focus = props.Disabled ? FocusMode::None : FocusMode::Tab,
		});
	}

	auto Button_t::operator()(
		const std::string& text,
		std::function<void(PointerEvent&)> cb
	) const -> Element
	{
		return (*this)({
			.OnPress = std::move(cb),
			.Children = {mocca::text(text)},
		});
	}
}
