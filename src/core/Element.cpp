#include "core/Element.h"
#include "core/Context.h"
#include "utils/ScopedProfiler.h"
#include <any>

namespace mocca
{
	// for the surface
	auto Element::Render(const ComponentFn& fn, std::uint64_t id) -> Element
	{
		mc_profileFunction();
		auto scope = useContext()->_beginComponent(id);
		auto produced = fn();
		return produced;
	}

	// anywhere else
	auto Element::Render(
		const ComponentPropsFn& fn,
		const std::any& props,
		std::uint64_t id
	) -> Element
	{
		auto scope = useContext()->_beginComponent(id);

		try
		{
			return fn(props);
		}
		catch (const std::bad_any_cast&)
		{
			mc_error(
				ErrorCode::UserSide,
				"component props do not match the component that renders them, "
				"rendering nothing"
			);
			return Element{};
		}
	}
}
