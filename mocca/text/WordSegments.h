#pragma once
#include <cstdint>
#include <string_view>
#include <utility>
#include <vector>

namespace mocca::mtext
{
	enum class SegmentKind : uint8_t
	{
		Word,
		Punctuation,
		Space,
	};

	struct Segment
	{
		uint32_t Start = 0;
		uint32_t End = 0;
		SegmentKind Kind = SegmentKind::Punctuation;
	};

	class WordSegments
	{
	public:
		explicit WordSegments(std::string_view text);

		[[nodiscard]] auto PrevStart(uint32_t byte) const -> uint32_t;
		[[nodiscard]] auto NextEnd(uint32_t byte) const -> uint32_t;
		[[nodiscard]] auto NextStart(uint32_t byte) const -> uint32_t;
		[[nodiscard]] auto RangeAt(uint32_t byte) const
			-> std::pair<uint32_t, uint32_t>;

	private:
		[[nodiscard]] auto _clusterIndexAt(uint32_t byte) const -> std::size_t;
		[[nodiscard]] auto _extendLeft(std::size_t index) const -> std::size_t;
		[[nodiscard]] auto _extendRight(std::size_t index) const -> std::size_t;

		std::string_view _text;
		std::vector<Segment> _clusters;
	};
}
