#pragma once
#include <cstddef>
#include <span>

namespace mocca::mtext::detail
{
	auto embeddedInterFont() -> std::span<const std::byte>;
}
