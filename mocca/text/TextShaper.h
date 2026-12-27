#pragma once
#include "FontTypes.h"
#include "ShapeCache.h"
#include "core/Api.h"
#include "TextLayout.h"
#include "core/Identifiers.h"
#include "style/UnitContext.h"
#include "hb.h"
#include <atomic>
#include <bit>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string_view>
#include <unordered_map>

namespace mocca::styles
{
	class ComputedStyle;
}

namespace mocca::mtext::detail
{
	using FontPtr = std::unique_ptr<hb_font_t, decltype(&hb_font_destroy)>;

	struct FontKey
	{
		FontFaceId Face = SIZE_MAX;
		size_t Variations = 0;

		auto operator==(const FontKey&) const -> bool = default;
	};

	struct FontKeyHash
	{
		auto operator()(const FontKey& key) const -> size_t
		{
			size_t hash = std::hash<size_t>{}(key.Face);
			mocca::detail::hashCombine(hash, key.Variations);
			return hash;
		}
	};

	struct TextShaperStats
	{
		uint64_t ShapeCalls = 0;
		uint64_t ShapeHits = 0;
		uint64_t BidiResolves = 0;
	};

	class mc_api TextShaper
	{
	public:
		static auto Shape(
			std::string_view content,
			const TextLayoutStyle& style
		) -> std::shared_ptr<const ShapedText>;

		static auto ResolveFontMetrics(
			const styles::ComputedStyle& style,
			float fontSize
		) -> styles::detail::FontMetrics;

		static void PurgeCache();
		static auto GetStats() -> TextShaperStats;

	private:
		struct MetricsKey
		{
			FontFaceId Face = SIZE_MAX;
			size_t Variations = 0;
			uint32_t Features = 0;
			float Size = 0.0F;

			auto operator==(const MetricsKey&) const -> bool = default;
		};

		struct MetricsKeyHash
		{
			auto operator()(const MetricsKey& key) const -> size_t
			{
				size_t hash = std::hash<size_t>{}(key.Face);
				mocca::detail::hashCombine(hash, key.Variations);
				mocca::detail::hashCombine(hash, key.Features);
				mocca::detail::hashCombine(
					hash,
					std::hash<uint32_t>{}(std::bit_cast<uint32_t>(key.Size))
				);
				return hash;
			}
		};

		using FontCache = std::
			unordered_map<FontKey, std::shared_ptr<hb_font_t>, FontKeyHash>;
		using MetricsCache = std::unordered_map<
			MetricsKey,
			styles::detail::FontMetrics,
			MetricsKeyHash>;

		static std::mutex fontCacheMutex;
		static FontCache fontCache;
		static std::mutex metricsCacheMutex;
		static MetricsCache metricsCache;

		static auto ReportNoFace() -> std::shared_ptr<const ShapedText>;
		static auto FontFor(
			hb_face_t* face,
			FontFaceId id,
			const std::vector<hb_variation_t>& variations
		) -> std::shared_ptr<hb_font_t>;

		static std::atomic<uint64_t> shapeCalls;
		static std::atomic<uint64_t> shapeHits;
		static std::atomic<uint64_t> bidiResolves;
		static ShapeCache cache;
		static std::atomic<uint64_t> nextShapedId;
		static std::atomic<bool> warnedNoFace;
	};
}
