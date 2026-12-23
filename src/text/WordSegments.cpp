#include "text/WordSegments.h"
#include "text/Unicode.h"

#include <utf8proc.h>

namespace mocca::mtext
{
	namespace
	{
		auto IsSpace(char32_t cp) -> bool
		{
			return cp == U' ' || cp == U'\t' || cp == U'\n' || cp == U'\r' ||
				   cp == U'\f' || cp == U'\v' || cp == 0x00A0 || cp == 0x2028 ||
				   cp == 0x2029 || cp == 0x3000;
		}

		auto FirstCodepoint(std::string_view text, uint32_t at) -> char32_t
		{
			utf8proc_int32_t cp = 0;
			auto length = utf8proc_iterate(
				reinterpret_cast<const utf8proc_uint8_t*>(text.data() + at),
				static_cast<utf8proc_ssize_t>(text.size() - at),
				&cp
			);
			return length > 0 ? static_cast<char32_t>(cp) : char32_t{0xFFFD};
		}

		auto Classify(char32_t cp) -> SegmentKind
		{
			if (IsSpace(cp))
			{
				return SegmentKind::Space;
			}

			if (cp == U'\'' || cp == 0x2019 || cp == U'_')
			{
				return SegmentKind::Word;
			}

			switch (utf8proc_category(static_cast<utf8proc_int32_t>(cp)))
			{
			case UTF8PROC_CATEGORY_LU:
			case UTF8PROC_CATEGORY_LL:
			case UTF8PROC_CATEGORY_LT:
			case UTF8PROC_CATEGORY_LM:
			case UTF8PROC_CATEGORY_LO:
			case UTF8PROC_CATEGORY_ND:
			case UTF8PROC_CATEGORY_NL:
			case UTF8PROC_CATEGORY_NO:
			case UTF8PROC_CATEGORY_MN:
			case UTF8PROC_CATEGORY_MC:
			case UTF8PROC_CATEGORY_ME:
			case UTF8PROC_CATEGORY_PC:
				return SegmentKind::Word;
			default:
				return SegmentKind::Punctuation;
			}
		}
	}

	WordSegments::WordSegments(std::string_view text) : _text(text)
	{
		_clusters.reserve(text.size());
		uint32_t cursor = 0;
		while (cursor < text.size())
		{
			auto next = Unicode::NextGraphemeBoundary(text, cursor);
			_clusters.push_back(
				Segment{
					.Start = cursor,
					.End = next,
					.Kind = Classify(FirstCodepoint(text, cursor)),
				}
			);
			cursor = next;
		}
	}

	auto WordSegments::_clusterIndexAt(uint32_t byte) const -> std::size_t
	{
		for (std::size_t i = 0; i < _clusters.size(); ++i)
		{
			if (byte < _clusters[i].End)
			{
				return i;
			}
		}
		return _clusters.size();
	}

	auto WordSegments::_extendLeft(std::size_t index) const -> std::size_t
	{
		if (index >= _clusters.size())
		{
			return index;
		}

		auto kind = _clusters[index].Kind;
		while (index > 0 && _clusters[index - 1].Kind == kind)
		{
			--index;
		}
		return index;
	}

	auto WordSegments::_extendRight(std::size_t index) const -> std::size_t
	{
		if (index >= _clusters.size())
		{
			return index;
		}

		auto kind = _clusters[index].Kind;
		while (index + 1 < _clusters.size() &&
			   _clusters[index + 1].Kind == kind)
		{
			++index;
		}
		return index;
	}

	auto WordSegments::PrevStart(uint32_t byte) const -> uint32_t
	{
		if (_clusters.empty() || byte == 0)
		{
			return 0;
		}

		auto index = _clusterIndexAt(std::min(byte, _clusters.back().End) - 1);

		while (index > 0 && _clusters[index].Kind == SegmentKind::Space)
		{
			--index;
		}
		if (_clusters[index].Kind == SegmentKind::Space)
		{
			return 0;
		}

		return _clusters[_extendLeft(index)].Start;
	}

	auto WordSegments::NextEnd(uint32_t byte) const -> uint32_t
	{
		if (_clusters.empty())
		{
			return 0;
		}

		auto index = _clusterIndexAt(byte);
		while (index < _clusters.size() &&
			   _clusters[index].Kind == SegmentKind::Space)
		{
			++index;
		}
		if (index >= _clusters.size())
		{
			return static_cast<uint32_t>(_text.size());
		}

		return _clusters[_extendRight(index)].End;
	}

	auto WordSegments::NextStart(uint32_t byte) const -> uint32_t
	{
		if (_clusters.empty())
		{
			return 0;
		}

		auto index = _clusterIndexAt(byte);
		while (index < _clusters.size() &&
			   _clusters[index].Kind == SegmentKind::Space)
		{
			++index;
		}
		if (index >= _clusters.size())
		{
			return static_cast<uint32_t>(_text.size());
		}

		return _clusters[_extendLeft(index)].Start;
	}

	auto WordSegments::RangeAt(uint32_t byte) const
		-> std::pair<uint32_t, uint32_t>
	{
		if (_clusters.empty())
		{
			return {0, 0};
		}

		if (byte >= _text.size())
		{
			auto index = _clusters.size() - 1;
			while (index > 0 && _clusters[index].Kind == SegmentKind::Space)
			{
				--index;
			}
			return {
				_clusters[_extendLeft(index)].Start,
				_clusters[_extendRight(index)].End,
			};
		}

		auto index = _clusterIndexAt(byte);
		return {
			_clusters[_extendLeft(index)].Start,
			_clusters[_extendRight(index)].End,
		};
	}
}
