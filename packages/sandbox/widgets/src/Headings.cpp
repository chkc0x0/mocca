#include "../Headings.h"
#include "core/Element.h"
#include "style/StyleBuilder.h"
#include "widgets/Separator.h"

namespace sandbox
{
	auto h1(const std::string& text) -> mocca::Element
	{
		return mocca::text({
			.A11y = mocca::a11y({
				.Role = mocca::aria::Role::Heading,
				.Level = 1,
			}),
			.Style =
				{
					mocca::styles::FontSize(28),
					mocca::styles::FontWeight(600),
				},
			.Content = text,
		});
	}

	auto h2(const std::string& text) -> mocca::Element
	{
		return mocca::box({
			.Style =
				{
					mocca::styles::Width(mocca::styles::percent(100)),
					mocca::styles::GapHorizontal(16),
				},
			.Children = {
				mocca::text({
					.A11y = mocca::a11y({
						.Role = mocca::aria::Role::Heading,
						.Level = 2,
					}),
					.Style =
						{
							mocca::styles::FontSize(18),
							mocca::styles::FontWeight(500),
							mocca::styles::FlexShrink(0),
						},
					.Content = text,
				}),
				mocca::widgets::Separator({.Decorative = true}),
			},
		});
	}

	auto h3(const std::string& text) -> mocca::Element
	{
		return mocca::text({
			.A11y = mocca::a11y({
				.Role = mocca::aria::Role::Heading,
				.Level = 3,
			}),
			.Style =
				{
					mocca::styles::FontSize(15),
					mocca::styles::FontWeight(500),
				},
			.Content = text,
		});
	}
}
