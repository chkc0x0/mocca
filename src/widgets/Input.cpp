#include "widgets/Input.h"
#include "style/StyleBuilder.h"
#include "widgets/InputBase.h"

namespace mocca::widgets
{
	auto Input_t::_render(const InputProps& props) const -> Element
	{
		auto sheet = useStyleSheet(
			{
				{
					.Selector = "InputBase",
					.Declarations =
						{
							styles::Border(styles::px(2)),
							styles::BorderColor(Color::Oklch(0.285, 0, 0)),
							styles::Width(styles::px(props.Size * 16)),
							styles::Padding(styles::px(6), styles::px(8)),
							styles::BorderRadius(styles::px(10)),
						},
				},
			},
			deps(props.Size)
		);

		return InputBase({
			.Ref = props.Ref,
			.A11y = props.A11y,
			.Id = props.Id,
			.Class = props.Class,
			.Sheet = sheet,
			.Value = props.Value,
			.DefaultValue = props.DefaultValue,
			.OnValueChange = props.OnValueChange,
			.Events = props.Events,
			.Placeholder = props.Placeholder,
			.ReadOnly = props.ReadOnly,
			.Disabled = props.Disabled,
			.AutoFocus = true,
			.Blink = true,
			.MaxGraphemes = props.MaxGraphemes,
			.Controller = props.Controller,
			.Children = props.Children,
		});
	}
}
