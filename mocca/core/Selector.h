#pragma once
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace mocca
{
	struct Part;

	namespace detail
	{
		struct Node;

		enum class ShapeFlag : uint8_t
		{
			FirstChild = 1U << 0,
			LastChild = 1U << 1,
			OnlyChild = 1U << 2,
			NthChild = 1U << 3,
			Root = 1U << 4,
			Empty = 1U << 5,
		};
	}

	enum class Combinator : uint8_t
	{
		Descendant,	  // "a b"
		Child,		  // "a > b"
		NextSibling,  // "a + b"
		LaterSibling, // "a ~ b"
	};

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

		[[nodiscard]] auto Complex() const -> bool
		{
			return _steps.size() > 1;
		}

		[[nodiscard]] auto Id() const -> std::string_view
		{
			return _steps.empty() ? std::string_view{} : _steps.back().Match.Id;
		}
		[[nodiscard]] auto Kind() const -> std::string_view
		{
			return _steps.empty() ? std::string_view{}
								  : _steps.back().Match.Kind;
		}
		[[nodiscard]] auto Classes() const -> const std::vector<std::string>&
		{
			static const std::vector<std::string> None;
			return _steps.empty() ? None : _steps.back().Match.Classes;
		}
		[[nodiscard]] auto States() const -> const std::vector<std::string>&
		{
			static const std::vector<std::string> None;
			return _steps.empty() ? None : _steps.back().Match.States;
		}

		[[nodiscard]] auto StateBits() const -> std::uint32_t
		{
			return _steps.empty() ? 0 : _steps.back().Match.StateBits;
		}
		[[nodiscard]] auto Part() const -> std::string_view
		{
			return _steps.empty() ? std::string_view{}
								  : _steps.back().Match.Part;
		}

		[[nodiscard]] auto Pseudo() const -> std::string_view
		{
			return _steps.empty() ? std::string_view{}
								  : _steps.back().Match.Pseudo;
		}
		[[nodiscard]] auto SurfaceId() const -> std::string_view
		{
			return _steps.empty() ? std::string_view{}
								  : _steps.back().Match.SurfaceId;
		}

		[[nodiscard]] auto Specificity() const -> std::uint32_t
		{
			return _specificity;
		}

		[[nodiscard]] auto Structural() const -> bool
		{
			return _structural;
		}

		[[nodiscard]] auto Matches(const detail::Node& node) const -> bool;

		[[nodiscard]] auto MatchesPart(
			const detail::Node& host,
			const struct Part& part
		) const -> bool;

		[[nodiscard]] auto SpecificityFor(const detail::Node& node) const
			-> std::uint32_t;

		[[nodiscard]] auto SpecificityForPart(
			const detail::Node& host,
			const struct Part& part
		) const -> std::uint32_t;

		auto operator==(const Selector& other) const -> bool
		{
			return _text == other._text;
		}

	private:
		struct Compound
		{
			std::string Id;
			std::string Kind;
			std::vector<std::string> Classes;
			std::vector<std::string> States;
			std::uint32_t StateBits = 0;
			std::uint32_t Shape = 0;
			int Nth = 0;
			std::string SurfaceId;
			std::string Part;
			std::string Pseudo;
		};

		struct Step
		{
			Combinator Op = Combinator::Descendant;
			Compound Match;
		};

		void _parse();

		[[nodiscard]] auto _parseCompound(
			std::string_view text,
			std::size_t& i,
			Compound& compound
		) -> bool;
		[[nodiscard]] auto
		_parseId(std::string_view text, std::size_t& i, Compound& compound)
			-> bool;
		[[nodiscard]] auto
		_parsePseudo(std::string_view text, std::size_t& i, Compound& compound)
			-> bool;
		[[nodiscard]] auto _parsePseudoElement(
			std::string_view text,
			std::size_t& i,
			Compound& compound
		) -> bool;
		static void ApplyPseudoName(std::string_view name, Compound& compound);
		[[nodiscard]] auto _parseCombinator(
			std::string_view text,
			std::size_t& i,
			bool hadSpace,
			Combinator& op
		) -> bool;

		void _summarize();
		void _fail(std::string_view reason);

		[[nodiscard]] auto _matchStep(
			const detail::Node& node,
			std::size_t index,
			std::size_t& consumedClasses
		) const -> bool;
		[[nodiscard]] auto _matchRelated(
			const detail::Node& node,
			std::size_t index,
			Combinator op,
			std::size_t& consumedClasses
		) const -> bool;

		std::string _text;
		std::vector<Step> _steps;
		std::uint32_t _specificity = 0;
		bool _structural = false;
		bool _valid = false;
	};
}
