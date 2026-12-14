#include "widgets/Separator.h"
#include "core/Hooks.h"
#include "style/StyleBuilder.h"
#include "style/StyleList.h"

namespace mocca::widgets
{
	auto Separator_t::_render(const SeparatorProps& props) const -> Element
	{
		auto* hookNode = useNode();
		auto* node = props.Ref != nullptr ? props.Ref : hookNode;

		// styles straight from ui-sdk's web.css
		styles::StyleList style = {
			styles::AlignSelf(styles::Alignment::Center),
			styles::Width(styles::percent(100)),
			styles::Height(1),
			styles::BackgroundColor(Color::Oklch(0.285, 0, 0))
		};

		if (props.Vertical)
		{
			style.Add(
				{styles::FlexShrink(0),
				 styles::AlignSelf(styles::Alignment::Stretch),
				 styles::Width(1),
				 styles::Height(styles::Auto),
				 styles::MinHeight(16)}
			);
		}

		aria::A11y a11y_ = props.A11y;

		if (a11y_ == nullptr && !props.Decorative)
		{
			a11y_ = a11y({.Role = aria::Role::Splitter});
		}

		return box({
			.A11y = a11y_,
			.Style = style,
			.Ref = node,
		});
	}
}
