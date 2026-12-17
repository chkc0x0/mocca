#include "core/Selector.h"
#include "widgets/ComponentName.h"
#include "core/Logger.h"
#include "core/Node.h"
#include "core/Part.h"
#include "core/Surface.h"
#include <algorithm>
#include <cctype>

namespace mocca
{
	auto isSpace(char c) -> bool
	{
		return c == ' ' || c == '\t' || c == '\n' || c == '\r';
	}

	auto isNameByte(char c) -> bool
	{
		if (static_cast<unsigned char>(c) >= 0x80)
		{
			return true;
		}

		return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '-' ||
			   c == '_';
	}

	auto componentNameMatches(std::string_view name, std::string_view wanted)
		-> bool
	{
		if (name == wanted)
		{
			return true;
		}

		return mocca::detail::normalizeComponentName(name) == wanted;
	}

	auto readName(std::string_view text, std::size_t& i) -> std::string
	{
		std::size_t begin = i;
		while (i < text.size() && isNameByte(text[i]))
		{
			i++;
		}

		return std::string(text.substr(begin, i - begin));
	}

	auto isShapeKeyword(std::string_view name) -> bool
	{
		return name == "first-child" || name == "last-child" ||
			   name == "only-child" || name == "root" || name == "empty";
	}

	void Selector::_fail(std::string_view reason)
	{
		_valid = false;
		mc_warning("invalid selector \"{}\": {}", _text, reason);
	}

	void Selector::_parse()
	{
		_steps.clear();
		_valid = false;

		if (_text.empty())
		{
			return;
		}

		std::string_view text{_text};
		std::size_t i = 0;

		while (i < text.size() && isSpace(text[i]))
		{
			i++;
		}

		if (i >= text.size())
		{
			_fail("empty selector");
			return;
		}

		Combinator op = Combinator::Descendant;

		for (;;)
		{
			Compound compound;

			if (text[i] == '*')
			{
				compound.Kind = "*";
				i++;
			}
			else if (isNameByte(text[i]))
			{
				compound.Kind = readName(text, i);
			}

			for (;;)
			{
				if (i >= text.size())
				{
					break;
				}

				if (text[i] == '#')
				{
					i++;

					if (i < text.size() && text[i] == '#')
					{
						i++;
						auto surface = readName(text, i);
						if (surface.empty())
						{
							_fail("## needs a surface id");
							return;
						}

						if (!compound.SurfaceId.empty())
						{
							_fail("more than one surface id in a compound");
							return;
						}

						compound.SurfaceId = std::move(surface);
						continue;
					}

					auto name = readName(text, i);
					if (name.empty())
					{
						_fail("an id needs a name");
						return;
					}

					if (!compound.Id.empty())
					{
						_fail("more than one id in a compound");
						return;
					}

					compound.Id = std::move(name);
					continue;
				}

				if (text[i] == '.')
				{
					i++;
					auto name = readName(text, i);
					if (name.empty())
					{
						_fail("a class needs a name");
						return;
					}

					compound.Classes.push_back(std::move(name));
					continue;
				}

				if (text[i] != ':')
				{
					break;
				}

				i++;

				if (i < text.size() && text[i] == ':')
				{
					i++;
					if (readName(text, i) != "part")
					{
						_fail("only ::part() is a known pseudo element");
						return;
					}

					if (!compound.Part.empty())
					{
						_fail("more than one part in a compound");
						return;
					}

					if (i >= text.size() || text[i] != '(')
					{
						_fail("::part needs a name in parentheses");
						return;
					}

					i++;

					while (i < text.size() && isSpace(text[i]))
					{
						i++;
					}

					compound.Part = readName(text, i);
					if (compound.Part.empty())
					{
						_fail("::part needs a name");
						return;
					}

					while (i < text.size() && isSpace(text[i]))
					{
						i++;
					}

					if (i >= text.size() || text[i] != ')')
					{
						_fail("unclosed ::part()");
						return;
					}

					i++;
					continue;
				}

				auto name = readName(text, i);
				if (name.empty())
				{
					_fail("a pseudo class needs a name");
					return;
				}

				if (i < text.size() && text[i] == '(')
				{
					i++;

					std::size_t begin = i;
					while (i < text.size() && text[i] != ')')
					{
						i++;
					}

					if (i >= text.size())
					{
						_fail("unclosed pseudo class arguments");
						return;
					}

					std::string_view arg = text.substr(begin, i - begin);
					i++;

					if (name != "nth-child")
					{
						_fail("unknown functional pseudo class");
						return;
					}

					auto value = 0;
					try
					{
						value = std::stoi(std::string(arg));
					}
					catch (const std::exception&)
					{
						_fail(":nth-child needs a number");
						return;
					}

					if (value < 1)
					{
						_fail(":nth-child counts from 1");
						return;
					}

					compound.Shape |= static_cast<std::uint32_t>(
						detail::ShapeFlag::NthChild
					);
					compound.Nth = value;
					continue;
				}

				if (auto state = detail::stateFromName(name);
					state != ElementState::None)
				{
					compound.StateBits |= detail::stateMask(state);
				}
				else if (isShapeKeyword(name))
				{
					using detail::ShapeFlag;

					if (name == "first-child")
					{
						compound.Shape |= static_cast<std::uint32_t>(
							ShapeFlag::FirstChild
						);
					}
					else if (name == "last-child")
					{
						compound.Shape |= static_cast<std::uint32_t>(
							ShapeFlag::LastChild
						);
					}
					else if (name == "only-child")
					{
						compound.Shape |= static_cast<std::uint32_t>(
							ShapeFlag::OnlyChild
						);
					}
					else if (name == "root")
					{
						compound.Shape |= static_cast<std::uint32_t>(
							ShapeFlag::Root
						);
					}
					else
					{
						compound.Shape |= static_cast<std::uint32_t>(
							ShapeFlag::Empty
						);
					}
				}
				else
				{
					compound.States.push_back(std::move(name));
				}
			}

			if (compound.Kind.empty() && compound.Id.empty() &&
				compound.SurfaceId.empty() && compound.Classes.empty() &&
				compound.States.empty() && compound.StateBits == 0 &&
				compound.Shape == 0 && compound.Part.empty())
			{
				_fail("empty compound");
				return;
			}

			_steps.push_back(Step{.Op = op, .Match = std::move(compound)});

			std::size_t before = i;
			while (i < text.size() && isSpace(text[i]))
			{
				i++;
			}

			bool hadSpace = i != before;

			if (i >= text.size())
			{
				break;
			}

			if (!_steps.back().Match.Part.empty())
			{
				_fail("a part must be the last thing in a selector");
				return;
			}

			if (text[i] == '>' || text[i] == '+' || text[i] == '~')
			{
				op = (text[i] == '>')	? Combinator::Child
					 : (text[i] == '+') ? Combinator::NextSibling
										: Combinator::LaterSibling;
				i++;

				while (i < text.size() && isSpace(text[i]))
				{
					i++;
				}

				if (i >= text.size())
				{
					_fail("a combinator needs something after it");
					return;
				}

				continue;
			}

			if (!hadSpace)
			{
				_fail("unexpected character");
				return;
			}

			op = Combinator::Descendant;
		}

		_valid = true;

		std::uint32_t a = 0;
		std::uint32_t b = 0;
		std::uint32_t c = 0;

		for (const auto& step : _steps)
		{
			const Compound& m = step.Match;

			a += m.Id.empty() ? 0U : 1U;
			b += static_cast<std::uint32_t>(m.Classes.size());
			b += static_cast<std::uint32_t>(m.States.size());
			b += m.StateBits == 0 ? 0U : 1U;
			b += m.Shape == 0 ? 0U : 1U;
			b += m.SurfaceId.empty() ? 0U : 1U;
			c += (!m.Kind.empty() && m.Kind != "*") ? 1U : 0U;
			c += m.Part.empty() ? 0U : 1U;
		}

		_specificity = 1 + ((std::min(a, 1023U) << 20U) |
							(std::min(b, 1023U) << 10U) | std::min(c, 1023U));

		_structural = false;
		for (const auto& step : _steps)
		{
			if (step.Op == Combinator::NextSibling ||
				step.Op == Combinator::LaterSibling || step.Match.Shape != 0)
			{
				_structural = true;
			}
		}
	}

	auto matchCompound(const auto& compound, const detail::Node& node)
		-> std::optional<std::size_t>
	{
		std::size_t consumedClasses = 0;
		if (!compound.Id.empty() && node.ElementId != compound.Id)
		{
			return std::nullopt;
		}

		if (!compound.SurfaceId.empty())
		{
			if (node.Surface == nullptr ||
				node.Surface->GetId() != compound.SurfaceId)
			{
				return std::nullopt;
			}

			bool bare = compound.Id.empty() && compound.Kind.empty() &&
						compound.Classes.empty() && compound.States.empty() &&
						compound.StateBits == 0 && compound.Shape == 0 &&
						compound.Part.empty();

			if (bare && node.Parent != nullptr)
			{
				return std::nullopt;
			}
		}

		if (!compound.Kind.empty() && compound.Kind != "*")
		{
			const std::string& kind = compound.Kind;

			if (kind == "box")
			{
				if (!node.IsBox())
				{
					return std::nullopt;
				}
			}
			else if (kind == "text")
			{
				if (!node.IsText())
				{
					return std::nullopt;
				}
			}
			else if (kind == "component")
			{
				if (!node.IsComponent())
				{
					return std::nullopt;
				}
			}
			else if (kind == "fragment")
			{
				if (!node.IsFragment())
				{
					return std::nullopt;
				}
			}
			else if (kind == "path")
			{
				if (!node.IsPath())
				{
					return std::nullopt;
				}
			}
			else
			{
				if (!node.IsComponent())
				{
					return std::nullopt;
				}

				std::string_view full =
					std::get<ComponentElement>(node.Kind).Name;

				bool matched = false;
				for (std::size_t take = compound.Classes.size() + 1; take > 0;
					 --take)
				{
					std::string candidate(kind);
					for (std::size_t i = 0; i + 1 < take; ++i)
					{
						candidate.push_back('.');
						candidate += compound.Classes[i];
					}

					if (componentNameMatches(full, candidate))
					{
						consumedClasses = take - 1;
						matched = true;
						break;
					}
				}

				if (!matched)
				{
					return std::nullopt;
				}
			}
		}

		for (std::size_t c = consumedClasses; c < compound.Classes.size(); ++c)
		{
			const std::string& name = compound.Classes[c];
			if (!node.HasClass(name))
			{
				return std::nullopt;
			}
		}

		if ((node.States & compound.StateBits) != compound.StateBits)
		{
			return std::nullopt;
		}

		for (const std::string& state : compound.States)
		{
			if (!node.HasState(state))
			{
				return std::nullopt;
			}
		}

		using detail::ShapeFlag;

		auto flags = compound.Shape;
		auto wants = [flags](ShapeFlag flag) -> bool
		{ return (flags & static_cast<std::uint32_t>(flag)) != 0; };

		if (wants(ShapeFlag::Root) && node.Parent != nullptr)
		{
			return std::nullopt;
		}

		if (wants(ShapeFlag::Empty) && !node.Children.empty())
		{
			return std::nullopt;
		}

		if (wants(ShapeFlag::FirstChild) || wants(ShapeFlag::LastChild) ||
			wants(ShapeFlag::OnlyChild) || wants(ShapeFlag::NthChild))
		{
			bool hasPrevious = node.PreviousSibling() != nullptr;
			bool hasNext = node.NextSibling() != nullptr;

			if (wants(ShapeFlag::FirstChild) && hasPrevious)
			{
				return std::nullopt;
			}

			if (wants(ShapeFlag::LastChild) && hasNext)
			{
				return std::nullopt;
			}

			if (wants(ShapeFlag::OnlyChild) && (hasPrevious || hasNext))
			{
				return std::nullopt;
			}

			if (wants(ShapeFlag::NthChild) &&
				node.SiblingIndex() + 1 != compound.Nth)
			{
				return std::nullopt;
			}
		}

		return consumedClasses;
	}

	auto Selector::_matchRelated(
		const detail::Node& node,
		std::size_t index,
		Combinator op,
		std::size_t& consumedClasses
	) const -> bool
	{
		switch (op)
		{
		case Combinator::Child:
			return node.Parent != nullptr &&
				   _matchStep(*node.Parent, index, consumedClasses);
		case Combinator::Descendant:
			for (auto* parent = node.Parent; parent != nullptr;
				 parent = parent->Parent)
			{
				std::size_t used = 0;
				if (_matchStep(*parent, index, used))
				{
					consumedClasses += used;
					return true;
				}
			}
			return false;
		case Combinator::NextSibling:
		{
			auto* previous = node.PreviousSibling();
			return previous != nullptr &&
				   _matchStep(*previous, index, consumedClasses);
		}
		case Combinator::LaterSibling:
			for (auto* previous = node.PreviousSibling(); previous != nullptr;
				 previous = previous->PreviousSibling())
			{
				std::size_t used = 0;
				if (_matchStep(*previous, index, used))
				{
					consumedClasses += used;
					return true;
				}
			}
			return false;
		}

		return false;
	}

	auto Selector::_matchStep(
		const detail::Node& node,
		std::size_t index,
		std::size_t& consumedClasses
	) const -> bool
	{
		auto used = matchCompound(_steps[index].Match, node);
		if (!used)
		{
			return false;
		}

		consumedClasses += *used;

		if (index == 0)
		{
			return true;
		}

		return _matchRelated(
			node,
			index - 1,
			_steps[index].Op,
			consumedClasses
		);
	}

	auto Selector::Matches(const detail::Node& node) const -> bool
	{
		if (!_valid || _steps.empty())
		{
			return false;
		}

		if (!_steps.back().Match.Part.empty())
		{
			return false;
		}

		std::size_t consumed = 0;
		return _matchStep(node, _steps.size() - 1, consumed);
	}

	auto Selector::SpecificityFor(const detail::Node& node) const
		-> std::uint32_t
	{
		if (!_valid || _steps.empty() || !_steps.back().Match.Part.empty())
		{
			return 0;
		}

		std::size_t consumed = 0;
		if (!_matchStep(node, _steps.size() - 1, consumed))
		{
			return 0;
		}

		return _specificity - static_cast<std::uint32_t>(consumed << 10);
	}

	auto Selector::MatchesPart(
		const detail::Node& host,
		const struct Part& part
	) const -> bool
	{
		if (!_valid || _steps.empty())
		{
			return false;
		}

		const auto& rightmost = _steps.back().Match;
		if (rightmost.Part.empty() || ElementKey(rightmost.Part) != part.Name)
		{
			return false;
		}

		std::size_t consumed = 0;
		return _matchStep(host, _steps.size() - 1, consumed);
	}

	auto Selector::SpecificityForPart(
		const detail::Node& host,
		const struct Part& part
	) const -> std::uint32_t
	{
		if (!_valid || _steps.empty())
		{
			return 0;
		}

		const auto& rightmost = _steps.back().Match;
		if (rightmost.Part.empty() || ElementKey(rightmost.Part) != part.Name)
		{
			return 0;
		}

		std::size_t consumed = 0;
		if (!_matchStep(host, _steps.size() - 1, consumed))
		{
			return 0;
		}

		return _specificity - static_cast<std::uint32_t>(consumed << 10);
	}
}
