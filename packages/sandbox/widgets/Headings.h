#pragma once
#include <string>

namespace mocca
{
	struct Element;
};

namespace sandbox
{
	auto h1(const std::string& text) -> mocca::Element;
	auto h2(const std::string& text) -> mocca::Element;
	auto h3(const std::string& text) -> mocca::Element;
}
