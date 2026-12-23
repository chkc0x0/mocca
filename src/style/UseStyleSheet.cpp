#include "core/Hooks.h"

namespace mocca
{
	auto useStyleSheet(
		std::initializer_list<SheetRule> rules,
		const std::vector<::mocca::detail::EffectDependency>& deps,
		SheetScopeOptions options
	) -> styles::SheetScope
	{
		auto source = std::vector<SheetRule>(rules);

		const auto& sheet = useMemo<std::shared_ptr<const styles::StyleSheet>>(
			[source = std::move(source), depth = options.Depth]()
				-> std::shared_ptr<const styles::StyleSheet>
			{
				auto built = std::make_shared<styles::StyleSheet>();
				for (const auto& rule : source)
				{
					built->Add(rule.Selector, rule.Declarations);
				}
				built->Depth = depth;

				return built;
			},
			deps
		);

		return styles::SheetScope{.Sheet = sheet.get()};
	}
}
