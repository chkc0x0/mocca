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

		while (!name.empty() && (name.back() == ' ' || name.back() == '\t' ||
								 name.back() == '>'))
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

	template <typename T> consteval auto className() -> std::string_view
	{
#ifdef __clang__
		constexpr std::string_view Prefix = "[T = ";
		constexpr std::string_view Suffix = "]";
		constexpr std::string_view Function = __PRETTY_FUNCTION__;
#elifdef __GNUC__
		constexpr std::string_view Prefix = "with T = ";
		constexpr std::string_view Suffix = ";";
		constexpr std::string_view Function = __PRETTY_FUNCTION__;
#elifdef _MSC_VER
		constexpr std::string_view Prefix = "class_name<";
		constexpr std::string_view Suffix = ">(void)";
		constexpr std::string_view Function = __FUNCSIG__;
#else
#	error "Unsupported compiler"
#endif

		constexpr auto Start = Function.find(Prefix) + Prefix.size();
		constexpr auto End = Function.rfind(Suffix);
		auto name = Function.substr(Start, End - Start);

		if (name.starts_with("class "))
		{
			name.remove_prefix(6);
		}
		else if (name.starts_with("struct "))
		{
			name.remove_prefix(7);
		}

		return name;
	}

	template <typename T> inline auto componentName() -> std::string_view
	{
		static const std::string Name{
			mocca::detail::normalizeComponentName(className<T>()),
		};
		return Name;
	}
}
