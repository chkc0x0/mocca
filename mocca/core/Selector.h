#pragma once
#include <string>
#include <string_view>
#include <vector>

namespace mocca
{
	namespace detail
	{
		struct Node;
	}

	class Selector
	{
	public:
		Selector() = default;
		Selector(std::string_view text) : _text(text)
		{
			_parse();
		}

		[[nodiscard]] auto Empty() const -> bool
		{
			return _text.empty();
		}

		[[nodiscard]] auto Valid() const -> bool
		{
			return _valid;
		}

		[[nodiscard]] auto Text() const -> std::string_view
		{
			return _text;
		}

		[[nodiscard]] auto Id() const -> std::string_view
		{
			return _id;
		}

		[[nodiscard]] auto Kind() const -> std::string_view
		{
			return _kind;
		}

		[[nodiscard]] auto Classes() const -> const std::vector<std::string>&
		{
			return _classes;
		}

		[[nodiscard]] auto Matches(const detail::Node& node) const -> bool;

		auto operator==(const Selector& other) const -> bool
		{
			return _text == other._text;
		}

	private:
		void _parse();
		void _fail(std::string_view reason);

		std::string _text;
		std::string _id;
		std::string _kind;
		std::vector<std::string> _classes;
		bool _valid = false;
	};
}
