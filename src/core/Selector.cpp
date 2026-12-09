#include "core/Selector.h"
#include "core/Logger.h"
#include "core/Node.h"

namespace mocca
{
	auto isNameByte(char c) -> bool
	{
		return c != '#' && c != '.' && c != '*' && c != ' ' && c != '\t' &&
			   c != '\n' && c != '>' && c != '+' && c != '~' && c != ':' &&
			   c != '[' && c != ']' && c != '(' && c != ')' && c != ',';
	}

	auto isKindName(std::string_view kind) -> bool
	{
		return kind == "box" || kind == "text" || kind == "component" ||
			   kind == "fragment";
	}

	void Selector::_fail(std::string_view reason)
	{
		_valid = false;
		mc_warning("invalid selector \"{}\": {}", _text, reason);
	}

	void Selector::_parse()
	{
		_id.clear();
		_kind.clear();
		_classes.clear();
		_valid = false;

		if (_text.empty())
		{
			return;
		}

		std::string_view text{_text};
		std::size_t i = 0;
		bool any = false;

		while (i < text.size())
		{
			char c = text[i];
			switch (c)
			{
			case '#':
			{
				if (!_id.empty())
				{
					_fail("more than one id");
					return;
				}

				std::size_t begin = ++i;
				while (i < text.size() && isNameByte(text[i]))
				{
					i++;
				}

				if (i == begin)
				{
					_fail("an id needs a name");
					return;
				}

				_id = text.substr(begin, i - begin);
				any = true;
				break;
			}
			case '.':
			{
				std::size_t begin = ++i;
				while (i < text.size() && isNameByte(text[i]))
				{
					i++;
				}

				if (i == begin)
				{
					_fail("a class needs a name");
					return;
				}

				_classes.emplace_back(text.substr(begin, i - begin));
				any = true;
				break;
			}
			case '*':
			{
				if (!_kind.empty())
				{
					_fail("more than one kind");
					return;
				}

				_kind = "*";
				i++;
				any = true;
				break;
			}
			default:
			{
				if (!isNameByte(c))
				{
					_fail(
						"only #id, .class, a node kind or * is supported, "
						"combinators are not"
					);
					return;
				}

				std::size_t begin = i;
				while (i < text.size() && isNameByte(text[i]))
				{
					i++;
				}

				std::string_view kind = text.substr(begin, i - begin);
				if (!isKindName(kind))
				{
					_fail("unknown node kind");
					return;
				}

				if (!_kind.empty())
				{
					_fail("more than one kind");
					return;
				}

				_kind = kind;
				any = true;
				break;
			}
			}
		}

		if (!any)
		{
			_fail("empty selector");
			return;
		}

		_valid = true;
	}

	auto Selector::Matches(const detail::Node& node) const -> bool
	{
		if (!_valid)
		{
			return false;
		}

		if (!_id.empty() && node.ElementId != _id)
		{
			return false;
		}

		if (!_kind.empty() && _kind != "*")
		{
			if (_kind == "box")
			{
				if (!node.IsBox())
				{
					return false;
				}
			}
			else if (_kind == "text")
			{
				if (!node.IsText())
				{
					return false;
				}
			}
			else if (_kind == "component")
			{
				if (!node.IsComponent())
				{
					return false;
				}
			}
			else if (!node.IsFragment())
			{
				return false;
			}
		}

		for (const std::string& name : _classes)
		{
			if (!node.HasClass(name))
			{
				return false;
			}
		}

		return true;
	}
}
