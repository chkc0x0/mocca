#include "core/Selector.h"
#include "widgets/ComponentName.h"
#include "core/Logger.h"
#include "core/Node.h"
#include "core/Part.h"
#include "core/Surface.h"
#include <algorithm>
#include <cctype>
#include <optional>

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

	struct ShapeKeyword
	{
		std::string_view Name;
		detail::ShapeFlag Flag;
	};

	constexpr ShapeKeyword ShapeKeywords[] = {
		{.Name = "first-child", .Flag = detail::ShapeFlag::FirstChild},
		{.Name = "last-child", .Flag = detail::ShapeFlag::LastChild},
		{.Name = "only-child", .Flag = detail::ShapeFlag::OnlyChild},
		{.Name = "root", .Flag = detail::ShapeFlag::Root},
		{.Name = "empty", .Flag = detail::ShapeFlag::Empty},
	};

	auto shapeFlagFromName(std::string_view name)
		-> std::optional<detail::ShapeFlag>
	{
		for (const auto& keyword : ShapeKeywords)
		{
			if (keyword.Name == name)
			{
				return keyword.Flag;
			}
		}

		return std::nullopt;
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

			if (!_parseCompound(text, i, compound))
			{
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

			if (!_steps.back().Match.Part.empty() ||
				!_steps.back().Match.Pseudo.empty())
			{
				_fail("pseudo element must be last thing in selector");
				return;
			}

			if (!_parseCombinator(text, i, hadSpace, op))
			{
				return;
			}
		}

		_valid = true;
		_summarize();
	}

	auto Selector::_parseCompound(
		std::string_view text,
		std::size_t& i,
		Compound& compound
	) -> bool
	{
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
				if (!_parseId(text, i, compound))
				{
					return false;
				}
			}
			else if (text[i] == '.')
			{
				i++;

				auto name = readName(text, i);
				if (name.empty())
				{
					_fail("a class needs a name");
					return false;
				}

				compound.Classes.push_back(std::move(name));
			}
			else if (text[i] == ':')
			{
				i++;

				if (!_parsePseudo(text, i, compound))
				{
					return false;
				}
			}
			else
			{
				break;
			}
		}

		if (compound.Kind.empty() && compound.Id.empty() &&
			compound.SurfaceId.empty() && compound.Classes.empty() &&
			compound.States.empty() && compound.StateBits == 0 &&
			compound.Shape == 0 && compound.Part.empty() &&
			compound.Pseudo.empty())
		{
			_fail("empty compound");
			return false;
		}

		return true;
	}

	auto Selector::_parseId(
		std::string_view text,
		std::size_t& i,
		Compound& compound
	) -> bool
	{
		i++;

		if (i < text.size() && text[i] == '#')
		{
			i++;

			auto surface = readName(text, i);
			if (surface.empty())
			{
				_fail("## needs a surface id");
				return false;
			}

			if (!compound.SurfaceId.empty())
			{
				_fail("more than one surface id in a compound");
				return false;
			}

			compound.SurfaceId = std::move(surface);
			return true;
		}

		auto name = readName(text, i);
		if (name.empty())
		{
			_fail("an id needs a name");
			return false;
		}

		if (!compound.Id.empty())
		{
			_fail("more than one id in a compound");
			return false;
		}

		compound.Id = std::move(name);
		return true;
	}

	auto Selector::_parsePseudo(
		std::string_view text,
		std::size_t& i,
		Compound& compound
	) -> bool
	{
		if (i < text.size() && text[i] == ':')
		{
			return _parsePseudoElement(text, i, compound);
		}

		auto name = readName(text, i);
		if (name.empty())
		{
			_fail("a pseudo class needs a name");
			return false;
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
				return false;
			}

			std::string_view arg = text.substr(begin, i - begin);
			i++;

			if (name != "nth-child")
			{
				_fail("unknown functional pseudo class");
				return false;
			}

			auto value = 0;
			try
			{
				value = std::stoi(std::string(arg));
			}
			catch (const std::exception&)
			{
				_fail(":nth-child needs a number");
				return false;
			}

			if (value < 1)
			{
				_fail(":nth-child counts from 1");
				return false;
			}

			compound.Shape |= static_cast<std::uint32_t>(
				detail::ShapeFlag::NthChild
			);
			compound.Nth = value;
			return true;
		}

		ApplyPseudoName(name, compound);
		return true;
	}

	auto Selector::_parsePseudoElement(
		std::string_view text,
		std::size_t& i,
		Compound& compound
	) -> bool
	{
		i++;

		auto name = readName(text, i);
		if (name.empty())
		{
			_fail("a pseudo element needs a name");
			return false;
		}

		if (name != "part")
		{
			if (i < text.size() && text[i] == '(')
			{
				_fail("invalid syntax; :: does not take parens");
				return false;
			}

			if (!compound.Pseudo.empty())
			{
				_fail("more than one pseudo element in a compound");
				return false;
			}

			compound.Pseudo = "::" + std::move(name);
			return true;
		}

		if (!compound.Part.empty())
		{
			_fail("more than one part in a compound");
			return false;
		}

		if (i >= text.size() || text[i] != '(')
		{
			_fail("::part needs a name in parentheses");
			return false;
		}

		i++;

		while (i < text.size() && isSpace(text[i]))
		{
			i++;
		}

		auto part = readName(text, i);
		if (part.empty())
		{
			_fail("::part needs a name");
			return false;
		}

		while (i < text.size() && isSpace(text[i]))
		{
			i++;
		}

		if (i >= text.size() || text[i] != ')')
		{
			_fail("unclosed ::part()");
			return false;
		}

		i++;

		compound.Part = std::move(part);
		return true;
	}

	void Selector::ApplyPseudoName(std::string_view name, Compound& compound)
	{
		if (auto state = detail::stateFromName(name);
			state != ElementState::None)
		{
			compound.StateBits |= detail::stateMask(state);
			return;
		}

		if (auto flag = shapeFlagFromName(name); flag.has_value())
		{
			compound.Shape |= static_cast<std::uint32_t>(*flag);
			return;
		}

		compound.States.emplace_back(name);
	}

	auto Selector::_parseCombinator(
		std::string_view text,
		std::size_t& i,
		bool hadSpace,
		Combinator& op
	) -> bool
	{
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
				return false;
			}

			return true;
		}

		if (!hadSpace)
		{
			_fail("unexpected character");
			return false;
		}

		op = Combinator::Descendant;
		return true;
	}

	void Selector::_summarize()
	{
		std::uint32_t a = 0;
		std::uint32_t b = 0;
		std::uint32_t c = 0;
		bool structural = false;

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
			c += m.Pseudo.empty() ? 0U : 1U;

			if (step.Op == Combinator::NextSibling ||
				step.Op == Combinator::LaterSibling || m.Shape != 0)
			{
				structural = true;
			}
		}

		_specificity = 1 + ((std::min(a, 1023U) << 20U) |
							(std::min(b, 1023U) << 10U) | std::min(c, 1023U));
		_structural = structural;
	}

	auto matchId(const auto& compound, const detail::Node& node) -> bool
	{
		return compound.Id.empty() || node.ElementId == compound.Id;
	}

	auto isBare(const auto& compound) -> bool
	{
		return compound.Id.empty() && compound.Kind.empty() &&
			   compound.Classes.empty() && compound.States.empty() &&
			   compound.StateBits == 0 && compound.Shape == 0 &&
			   compound.Part.empty() && compound.Pseudo.empty();
	}

	auto matchSurface(const auto& compound, const detail::Node& node) -> bool
	{
		if (compound.SurfaceId.empty())
		{
			return true;
		}

		if (node.Surface == nullptr ||
			node.Surface->GetId() != compound.SurfaceId)
		{
			return false;
		}

		return !(isBare(compound) && node.Parent != nullptr);
	}

	auto qualifiedName(
		std::string_view kind,
		const std::vector<std::string>& classes,
		std::size_t count
	) -> std::string
	{
		std::string name(kind);

		for (std::size_t i = 0; i < count; ++i)
		{
			name.push_back('.');
			name += classes[i];
		}

		return name;
	}

	auto matchKind(
		const auto& compound,
		const detail::Node& node,
		std::size_t& consumedClasses
	) -> bool
	{
		if (compound.Kind.empty() || compound.Kind == "*")
		{
			return true;
		}

		const std::string& kind = compound.Kind;

		if (kind == "box")
		{
			return node.IsBox();
		}

		if (kind == "text")
		{
			return node.IsText();
		}

		if (kind == "component")
		{
			return node.IsComponent();
		}

		if (kind == "fragment")
		{
			return node.IsFragment();
		}

		if (kind == "path")
		{
			return node.IsPath();
		}

		const detail::Node* source = &node;
		if (!node.IsComponent())
		{
			const auto* parent = node.Parent;
			if (parent == nullptr || !parent->IsComponent())
			{
				return false;
			}
			source = parent;
		}

		std::string_view full = std::get<ComponentElement>(source->Kind).Name;

		for (std::size_t take = compound.Classes.size() + 1; take > 0; --take)
		{
			if (componentNameMatches(
					full,
					qualifiedName(kind, compound.Classes, take - 1)
				))
			{
				consumedClasses = take - 1;
				return true;
			}
		}

		return false;
	}

	auto matchClasses(
		const auto& compound,
		const detail::Node& node,
		std::size_t from
	) -> bool
	{
		for (std::size_t c = from; c < compound.Classes.size(); ++c)
		{
			if (!node.HasClass(compound.Classes[c]))
			{
				return false;
			}
		}

		return true;
	}

	auto matchPseudo(const auto& compound, const detail::Node& node) -> bool
	{
		return compound.Pseudo.empty() || node.HasClass(compound.Pseudo);
	}

	auto matchStates(const auto& compound, const detail::Node& node) -> bool
	{
		if ((node.States & compound.StateBits) != compound.StateBits)
		{
			return false;
		}

		for (const std::string& state : compound.States)
		{
			if (!node.HasState(state))
			{
				return false;
			}
		}

		return true;
	}

	auto matchShape(const auto& compound, const detail::Node& node) -> bool
	{
		using detail::ShapeFlag;

		auto flags = compound.Shape;
		auto wants = [flags](ShapeFlag flag) -> bool
		{ return (flags & static_cast<std::uint32_t>(flag)) != 0; };

		if (wants(ShapeFlag::Root) && node.Parent != nullptr)
		{
			return false;
		}

		if (wants(ShapeFlag::Empty) && !node.Children.empty())
		{
			return false;
		}

		bool siblingDependent = wants(ShapeFlag::FirstChild) ||
								wants(ShapeFlag::LastChild) ||
								wants(ShapeFlag::OnlyChild) ||
								wants(ShapeFlag::NthChild);

		if (!siblingDependent)
		{
			return true;
		}

		bool hasPrevious = node.PreviousSibling() != nullptr;
		bool hasNext = node.NextSibling() != nullptr;

		if (wants(ShapeFlag::FirstChild) && hasPrevious)
		{
			return false;
		}

		if (wants(ShapeFlag::LastChild) && hasNext)
		{
			return false;
		}

		if (wants(ShapeFlag::OnlyChild) && (hasPrevious || hasNext))
		{
			return false;
		}

		return !wants(ShapeFlag::NthChild) ||
			   node.SiblingIndex() + 1 == compound.Nth;
	}

	auto matchCompound(const auto& compound, const detail::Node& node)
		-> std::optional<std::size_t>
	{
		std::size_t consumedClasses = 0;

		if (!matchId(compound, node) || !matchSurface(compound, node) ||
			!matchKind(compound, node, consumedClasses) ||
			!matchClasses(compound, node, consumedClasses) ||
			!matchPseudo(compound, node) || !matchStates(compound, node) ||
			!matchShape(compound, node))
		{
			return std::nullopt;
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
