#pragma once
#include <cstdint>

namespace mocca::behaviors
{
	struct CaretBlinkOptions
	{
		bool Enabled = true;
		bool Focused = false;
		bool Composing = false;
		float PeriodMs = 500.0F;
		std::uint64_t Activity = 0;
	};

	auto useCaretBlink(const CaretBlinkOptions& options) -> bool;
}
