#include "widgets/Switch.h"
#include "core/Hooks.h"
#include "style/StyleBuilder.h"
#include "widgets/ComponentTypes.h"
#include <utility>

namespace mocca::widgets
{
	auto Switch_t::_render(const SwitchProps& props) const -> Element
	{
		auto [value, setValue] = useState(props.DefaultValue);

		auto* hookNode = useNode();
		auto* node = props.Ref != nullptr ? props.Ref : hookNode;

		auto press = usePress({
			.Ref = node,
			.Disabled = props.Disabled,
			.OnPress = [setValue, props](auto& ev) -> auto
			{
				bool newVal;
				setValue(
					[&newVal](bool value) -> auto
					{
						newVal = !value;
						return !value;
					}
				);

				if (props.OnValueChange)
				{
					props.OnValueChange(newVal);
				}
			},
		});

		styles::StyleList style = {
			styles::Width(33),
			styles::Height(18),
			styles::BorderRadius(styles::percent(50)),
			styles::BackgroundColor(Color(value ? 0xe5e5e5 : 0x353535)),
			styles::CursorShape(
				props.Disabled ? CursorShapeType::NotAllowed
							   : CursorShapeType::Pointer
			),
			styles::Transition(
				styles::StyleProperty::All,
				anim::presets::springs::Smooth
			),
		};

		node->SetState(ElementState::Disabled, props.Disabled);
		node->SetState(ElementState::Checked, value);

		style.AddIf(
			node->IsFocusVisible(),
			{
				styles::OutlineColor(Color(0x5c8bff)),
				styles::OutlineWidth(styles::px(2)),
				styles::OutlineOffset(styles::px(2)),
			}
		);

		return box({
			// TODO: make a11y sparse and add + operator
			.A11y = props.A11y ? props.A11y
							   : a11y({
									 .Role = aria::Role::Switch,
									 .Disabled = props.Disabled,
									 .Toggled = value ? aria::Toggled::True
													  : aria::Toggled::False,
								 }),
			.Style = style,
			.Events = std::move(press.Events),
			.Parts =
				{
					part(
						"thumb",
						{
							styles::Margin(styles::px(2)),
							styles::Width(press.State.Hovered ? 18 : 14),
							styles::Height(14),
							styles::Left(
								value ? (press.State.Hovered ? 11 : 15) : 0
							),
							styles::BackgroundColor(
								Color(value ? 0x171717 : 0xfafafa)
							),
							styles::BorderRadius(styles::percent(50)),
							styles::Transition(
								styles::StyleProperty::All,
								anim::presets::springs::Lively
							),
						}
					),
				},
			.Ref = node,
			.Focus = props.Disabled ? FocusMode::None : FocusMode::Tab,
		});
	}
}
