#pragma once
#include "text/TextLayout.h"
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace mocca::styles
{
	class ComputedStyle;
}

namespace mocca::mtext::detail
{
	struct ShapedText;

	struct PreflightRun
	{
		uint64_t Stamp = 0;
		std::string Content;
		TextLayoutStyle Style;
	};

	struct PreflightStats
	{
		uint64_t Runs = 0;
		uint64_t Skipped = 0;
		uint64_t Jobs = 0;
		uint64_t InlineRuns = 0;
		uint64_t BlockedFrames = 0;
		uint64_t BlockedNanos = 0;
		uint64_t Timeouts = 0;
		uint64_t Rescues = 0;
	};

	class TextPreflight
	{
	public:
		static auto Stamp(
			std::string_view content,
			const styles::ComputedStyle& style
		) -> uint64_t;

		static void Run(std::vector<PreflightRun> runs);
		static auto Known(uint64_t stamp) -> bool;

		static auto Take(uint64_t stamp) -> std::shared_ptr<const ShapedText>;

		static void
		Store(uint64_t stamp, std::shared_ptr<const ShapedText> shaped);

		static void Reset();
		static auto Stats() -> PreflightStats;
		static void ResetStats();
	};
}
