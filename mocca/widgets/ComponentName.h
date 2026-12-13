#pragma once
#include <string>
#include <string_view>
#include <vector>

namespace mocca::detail
{
	inline auto normalizeComponentName(std::string_view name) -> std::string
	{
		if (auto paren = name.find('('); paren != std::string_view::npos)
		{
			name = name.substr(0, paren);
		}

		while (!name.empty() &&
			   (name.back() == ' ' || name.back() == '\t' || name.back() == '>'))
		{
			name.remove_suffix(1);
		}

		std::vector<std::string_view> segments;
		std::size_t begin = 0;
		for (;;)
		{
			auto sep = name.find("::", begin);
			if (sep == std::string_view::npos)
			{
				segments.push_back(name.substr(begin));
				break;
			}

			segments.push_back(name.substr(begin, sep - begin));
			begin = sep + 2;
		}

		auto strip = [](std::string_view segment) -> std::string_view
		{
			if (segment.ends_with("_t"))
			{
				segment.remove_suffix(2);
			}
			return segment;
		};

		std::size_t start = segments.size() - 1;
		for (std::size_t i = 0; i < segments.size(); ++i)
		{
			if (segments[i].ends_with("_t"))
			{
				start = i;
				break;
			}
		}

		std::string out;
		for (std::size_t i = start; i < segments.size(); ++i)
		{
			std::string_view segment = strip(segments[i]);
			if (segment.empty())
			{
				continue;
			}

			if (!out.empty())
			{
				out.push_back('.');
			}
			out.append(segment);
		}

		return out;
	}
}
