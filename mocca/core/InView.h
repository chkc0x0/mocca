#pragma once
#include "utils/Math.h"

namespace mocca
{
	struct InViewConfig
	{
	public:
		float Threshold = 0.0F;
		bool Once = false;
		EdgeSizes RootMargin{};

		constexpr auto operator==(const InViewConfig& other) const -> bool
		{
			return Threshold == other.Threshold && Once == other.Once &&
				   RootMargin.Top == other.RootMargin.Top &&
				   RootMargin.Right == other.RootMargin.Right &&
				   RootMargin.Bottom == other.RootMargin.Bottom &&
				   RootMargin.Left == other.RootMargin.Left;
		}
	};

	auto internInViewConfig(const InViewConfig& config) -> const InViewConfig*;

	struct InViewSpec
	{
	public:
		const InViewConfig* Config = nullptr;

		InViewSpec() = default;

		InViewSpec(const InViewConfig& config)
			: Config(internInViewConfig(config))
		{
		}

		explicit InViewSpec(const InViewConfig* config) : Config(config)
		{
		}

		[[nodiscard]] explicit operator bool() const
		{
			return Config != nullptr;
		}

		[[nodiscard]] auto operator->() const -> const InViewConfig*
		{
			return Config;
		}

		[[nodiscard]] auto operator*() const -> const InViewConfig&
		{
			return *Config;
		}

		auto operator==(const InViewSpec&) const -> bool = default;
	};

	inline auto inView(InViewConfig config = {}) -> InViewSpec
	{
		return InViewSpec{internInViewConfig(config)};
	}
}
