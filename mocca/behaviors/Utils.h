#pragma once

namespace mocca::behaviors
{
	constexpr auto foldAscii(char c) -> char
	{
		return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
	}
}	