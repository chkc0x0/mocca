#include "text/TextShaper.h"
#include "core/Application.h"
#include "core/Logger.h"
#include "utils/Metrics.h"
#include "hb-ot.h"
#include "style/ComputedStyle.h"
#include "style/StyleValue.h"
#include "text/TextResolve.h"
#include "text/TextUtils.h"
#include "text/FontCoverage.h"
#include "text/FontRegistry.h"
#include "text/FontTypes.h"
#include "utils/ScopedProfiler.h"
#include <algorithm>
#include <atomic>
#include <functional>
#include <optional>
#include <vector>

namespace mocca::mtext::detail
{
	std::atomic<uint64_t> TextShaper::shapeCalls{0};
	std::atomic<uint64_t> TextShaper::shapeHits{0};
	std::atomic<uint64_t> TextShaper::bidiResolves{0};
	ShapeCache TextShaper::cache{4096};
	std::atomic<uint64_t> TextShaper::nextShapedId{1};
	std::atomic<bool> TextShaper::warnedNoFace{false};

	constexpr int32_t TabSize = 8;

	auto hashVariations(const std::vector<hb_variation_t>& variations) -> size_t
	{
		size_t hash = std::hash<size_t>{}(variations.size());
		for (const auto& variation : variations)
		{
			mocca::detail::hashCombine(
				hash,
				std::hash<uint32_t>{}(variation.tag)
			);
			mocca::detail::hashCombine(
				hash,
				std::hash<float>{}(variation.value)
			);
		}
		return hash;
	}

	struct FontMetrics
	{
		int32_t Ascender = 0;
		int32_t Descender = 0;
		int32_t LineGap = 0;
	};

	auto metricsFor(hb_font_t* font, uint32_t upem) -> FontMetrics
	{
		hb_font_extents_t extents{};
		if (hb_font_get_h_extents(font, &extents) != 0)
		{
			return FontMetrics{
				.Ascender = extents.ascender,
				.Descender = -extents.descender,
				.LineGap = extents.line_gap,
			};
		}

		return FontMetrics{
			.Ascender = static_cast<int32_t>(static_cast<float>(upem) * 0.8F),
			.Descender = static_cast<int32_t>(static_cast<float>(upem) * 0.2F),
			.LineGap = 0,
		};
	}

	struct SpaceMetrics
	{
		int32_t Advance = 0;
		uint32_t Upem = 1000;
	};

	auto toVariationList(const std::vector<hb_variation_t>& variations)
		-> FontVariationList
	{
		FontVariationList out;
		out.Axes.reserve(variations.size());
		for (const auto& variation : variations)
		{
			out.Axes.push_back(
				FontVariation{
					.Tag = variation.tag,
					.Value = variation.value,
				}
			);
		}
		return out;
	}

	auto shapeItem(
		hb_font_t* font,
		hb_face_t* face,
		std::string_view content,
		const TextItem& item,
		const std::vector<hb_feature_t>& features,
		SpaceMetrics space,
		const FontVariationList& variations
	) -> ShapedItem
	{
		const char* data = content.empty() ? "" : content.data();
		auto offset = static_cast<int>(item.Start);
		auto length = static_cast<int>(item.End - item.Start);

		hb_buffer_t* buffer = hb_buffer_create();
		hb_buffer_add_utf8(
			buffer,
			data,
			static_cast<int>(content.size()),
			offset,
			length
		);

		unsigned inputCount = 0;
		hb_glyph_info_t* input = hb_buffer_get_glyph_infos(buffer, &inputCount);
		for (unsigned i = 0; i < inputCount; i++)
		{
			if (input[i].codepoint == '\t')
			{
				input[i].codepoint = ' ';
			}
		}

		hb_buffer_set_direction(
			buffer,
			((item.Level & 1) != 0) ? HB_DIRECTION_RTL : HB_DIRECTION_LTR
		);
		hb_buffer_set_script(buffer, static_cast<hb_script_t>(item.Script));

		unsigned flags = HB_BUFFER_FLAG_DEFAULT;
		if (item.Start == 0 || content[item.Start - 1] == '\n')
		{
			flags |= HB_BUFFER_FLAG_BOT;
		}
		if (item.End >= content.size() || content[item.End - 1] == '\n')
		{
			flags |= HB_BUFFER_FLAG_EOT;
		}
		hb_buffer_set_flags(buffer, static_cast<hb_buffer_flags_t>(flags));

		hb_buffer_guess_segment_properties(buffer);
		hb_shape(
			font,
			buffer,
			features.data(),
			static_cast<unsigned>(features.size())
		);

		unsigned count = 0;
		const hb_glyph_info_t* infos =
			hb_buffer_get_glyph_infos(buffer, &count);
		const hb_glyph_position_t* positions =
			hb_buffer_get_glyph_positions(buffer, &count);

		uint32_t upem = hb_face_get_upem(face);

		ShapedItem out;
		out.Face = item.Face;
		out.Variations = variations;
		out.Upem = upem;
		out.Start = item.Start;
		out.End = item.End;
		out.Level = item.Level;
		out.Glyphs.reserve(count);

		int32_t spaceAdvance = 0;
		if (space.Advance != 0 && space.Upem != 0)
		{
			spaceAdvance = static_cast<int32_t>(std::lround(
				static_cast<double>(space.Advance) * upem / space.Upem
			));
		}
		int32_t tabAdvance = spaceAdvance * TabSize;

		for (unsigned i = 0; i < count; i++)
		{
			uint32_t cluster = infos[i].cluster;
			uint32_t codepoint = (cluster < content.size())
									 ? static_cast<uint8_t>(content[cluster])
									 : 0;
			bool tab = codepoint == '\t' && tabAdvance != 0;
			bool blank = codepoint == ' ' && spaceAdvance != 0;

			out.Glyphs.push_back(
				ShapeGlyph{
					.GlyphId = infos[i].codepoint,
					.XAdvance = tab		? tabAdvance
								: blank ? spaceAdvance
										: positions[i].x_advance,
					.YAdvance = positions[i].y_advance,
					.XOffset = positions[i].x_offset,
					.YOffset = positions[i].y_offset,
					.Cluster = cluster,
				}
			);
		}

		FontMetrics metrics = metricsFor(font, upem);
		out.Ascender = metrics.Ascender;
		out.Descender = metrics.Descender;
		out.LineGap = metrics.LineGap;

		hb_buffer_destroy(buffer);
		return out;
	}

	struct AxisRange
	{
		float Min = 0;
		float Max = 0;
	};

	auto findAxis(hb_face_t* face, hb_tag_t tag) -> std::optional<AxisRange>;

	auto buildVariations(
		hb_face_t* face,
		const FontRequest& request,
		uint32_t handle
	) -> std::vector<hb_variation_t>;

	auto buildFeatures(uint32_t handle) -> std::vector<hb_feature_t>;

	std::mutex TextShaper::fontCacheMutex;
	TextShaper::FontCache TextShaper::fontCache;
	std::mutex TextShaper::metricsCacheMutex;
	TextShaper::MetricsCache TextShaper::metricsCache;

	auto TextShaper::FontFor(
		hb_face_t* face,
		FontFaceId id,
		const std::vector<hb_variation_t>& variations
	) -> std::shared_ptr<hb_font_t>
	{
		FontKey key{.Face = id, .Variations = hashVariations(variations)};

		std::scoped_lock lock{fontCacheMutex};
		if (auto it = fontCache.find(key); it != fontCache.end())
		{
			return it->second;
		}

		unsigned upem = hb_face_get_upem(face);
		hb_font_t* font = hb_font_create(face);
		hb_font_set_scale(font, static_cast<int>(upem), static_cast<int>(upem));
		hb_font_set_variations(
			font,
			variations.data(),
			static_cast<unsigned>(variations.size())
		);
		hb_ot_font_set_funcs(font);

		auto shared = std::shared_ptr<hb_font_t>(font, hb_font_destroy);
		fontCache.emplace(key, shared);
		return shared;
	}

	auto TextShaper::ReportNoFace() -> std::shared_ptr<const ShapedText>
	{
		if (!warnedNoFace.exchange(true, std::memory_order_acq_rel))
		{
			mc_error(
				ErrorCode::InvalidArgument,
				"no font face resolved for the requested family stack"
			);
		}
		return nullptr;
	}

	auto TextShaper::Shape(
		std::string_view content,
		const TextLayoutStyle& style
	) -> std::shared_ptr<const ShapedText>
	{
		mc_profileFunction();
		mocca::detail::Metrics::Scoped stage{
			mocca::detail::Metrics::Stage::TextShape
		};

		auto& registry = Application::main->Fonts();
		auto stack = registry.MatchStack(style.Families, style.Request);

		std::vector<FontFaceId> faces;
		faces.reserve(stack.Entries.size());
		for (const auto& entry : stack.Entries)
		{
			if (entry.Match)
			{
				faces.push_back(entry.Match.Id);
			}
		}

		if (faces.empty())
		{
			auto fallback = registry.DefaultFace();
			if (fallback == SIZE_MAX)
			{
				return ReportNoFace();
			}

			faces.push_back(fallback);
		}

		hb_face_t* strut = registry.Face(faces.front());
		if (strut == nullptr)
		{
			return ReportNoFace();
		}

		auto strutVariations =
			buildVariations(strut, style.Request, style.Variations);

		ShapeKey key{
			.Content = std::string(content),
			.Faces = faces,
			.Variations = hashVariations(strutVariations),
			.Features = style.Features,
			.Base = style.Base,
		};

		if (auto hit = cache.Find(key))
		{
			shapeHits.fetch_add(1, std::memory_order_relaxed);
			return hit;
		}

		shapeCalls.fetch_add(1, std::memory_order_relaxed);

		BidiResult bidi = resolveBidi(content, style.Base);
		if (bidi.UsedEngine)
		{
			bidiResolves.fetch_add(1, std::memory_order_relaxed);
		}

		auto features = buildFeatures(style.Features);

		uint32_t strutUpem = hb_face_get_upem(strut);
		auto strutFont = FontFor(strut, faces.front(), strutVariations);
		FontMetrics strutMetrics = metricsFor(strutFont.get(), strutUpem);

		hb_codepoint_t strutSpaceGlyph = 0;
		SpaceMetrics space;
		if (hb_font_get_nominal_glyph(strutFont.get(), ' ', &strutSpaceGlyph) !=
			0)
		{
			space.Advance =
				hb_font_get_glyph_h_advance(strutFont.get(), strutSpaceGlyph);
			space.Upem = strutUpem;
		}

		auto shaped = std::make_shared<ShapedText>();
		shaped->Id = nextShapedId.fetch_add(1, std::memory_order_relaxed);
		shaped->Variations = style.Variations;
		shaped->Features = style.Features;
		shaped->Content = std::string(content);

		shaped->StrutFace = faces.front();
		shaped->StrutVariations = toVariationList(strutVariations);
		shaped->StrutUpem = strutUpem;
		shaped->StrutAscender = strutMetrics.Ascender;
		shaped->StrutDescender = strutMetrics.Descender;
		shaped->StrutLineGap = strutMetrics.LineGap;

		shaped->Paragraphs = std::move(bidi.Paragraphs);

		for (const TextItem& item :
			 TextItem::Itemize(content, faces, bidi.Levels))
		{
			hb_face_t* face = registry.Face(item.Face);
			if (face == nullptr)
			{
				continue;
			}

			auto variations =
				buildVariations(face, style.Request, style.Variations);
			auto font = FontFor(face, item.Face, variations);

			ShapedItem shapedItem = shapeItem(
				font.get(),
				face,
				content,
				item,
				features,
				space,
				toVariationList(variations)
			);
			shaped->Items.push_back(std::move(shapedItem));
		}

		cache.Insert(key, shaped);
		return shaped;
	}

	auto TextShaper::GetStats() -> TextShaperStats
	{
		return TextShaperStats{
			.ShapeCalls = shapeCalls.load(std::memory_order_relaxed),
			.ShapeHits = shapeHits.load(std::memory_order_relaxed),
			.BidiResolves = bidiResolves.load(std::memory_order_relaxed),
		};
	}

	void TextShaper::PurgeCache()
	{
		cache.Clear();
		FontCoverage::Clear();

		{
			std::scoped_lock lock{fontCacheMutex};
			fontCache.clear();
		}
		{
			std::scoped_lock lock{metricsCacheMutex};
			metricsCache.clear();
		}

		warnedNoFace.store(false, std::memory_order_relaxed);
	}

	auto findAxis(hb_face_t* face, hb_tag_t tag) -> std::optional<AxisRange>
	{
		if (hb_ot_var_has_data(face) == 0)
		{
			return std::nullopt;
		}

		hb_ot_var_axis_info_t axes[32];
		unsigned count = 32;
		hb_ot_var_get_axis_infos(face, 0, &count, axes);
		for (unsigned i = 0; i < count; i++)
		{
			if (axes[i].tag == tag)
			{
				return AxisRange{
					.Min = axes[i].min_value,
					.Max = axes[i].max_value,
				};
			}
		}
		return std::nullopt;
	}

	auto buildVariations(
		hb_face_t* face,
		const FontRequest& request,
		uint32_t handle
	) -> std::vector<hb_variation_t>
	{
		std::vector<hb_variation_t> out;

		auto set = [&](hb_tag_t tag, float value) -> void
		{
			auto axis = findAxis(face, tag);
			if (!axis)
			{
				return;
			}

			float clamped = std::clamp(value, axis->Min, axis->Max);
			for (auto& existing : out)
			{
				if (existing.tag == tag)
				{
					existing.value = clamped;
					return;
				}
			}
			out.push_back(hb_variation_t{tag, clamped});
		};

		set(HB_TAG('w', 'g', 'h', 't'), request.Weight);
		set(HB_TAG('w', 'd', 't', 'h'), request.Stretch);
		if (request.Style == styles::FontStyleEnum::Oblique)
		{
			set(HB_TAG('s', 'l', 'n', 't'), -request.Slant);
		}

		if (handle != 0)
		{
			for (const auto& axis :
				 styles::detail::resolveFontVariations(handle).Axes)
			{
				set(axis.Tag, axis.Value);
			}
		}
		return out;
	}

	auto buildFeatures(uint32_t handle) -> std::vector<hb_feature_t>
	{
		std::vector<hb_feature_t> out;
		if (handle == 0)
		{
			return out;
		}

		const auto& features = styles::detail::resolveFontFeatures(handle);
		out.reserve(features.Axes.size());
		for (const auto& feature : features.Axes)
		{
			out.push_back(
				hb_feature_t{
					.tag = feature.Tag,
					.value = feature.Value,
					.start = 0,
					.end = HB_FEATURE_GLOBAL_END,
				}
			);
		}
		return out;
	}

	auto TextShaper::ResolveFontMetrics(
		const styles::ComputedStyle& style,
		float fontSize
	) -> styles::detail::FontMetrics
	{
		styles::detail::FontMetrics out{};
		if (Application::main == nullptr || fontSize <= 0.0F)
		{
			return out;
		}

		auto& registry = Application::main->Fonts();
		auto families = resolveFamilies(style);
		auto request = resolveFontRequest(style);
		auto stack = registry.MatchStack(families, request);

		FontFaceId faceId = SIZE_MAX;
		for (const auto& entry : stack.Entries)
		{
			if (entry.Match)
			{
				faceId = entry.Match.Id;
				break;
			}
		}
		if (faceId == SIZE_MAX)
		{
			faceId = registry.DefaultFace();
		}
		if (faceId == SIZE_MAX)
		{
			return out;
		}

		hb_face_t* face = registry.Face(faceId);
		if (face == nullptr)
		{
			return out;
		}

		auto variations = buildVariations(
			face,
			request,
			style.Get<styles::StyleProperty::FontVariationSettings>()
		);
		uint32_t features =
			style.Get<styles::StyleProperty::FontFeatureSettings>();
		size_t variationHash = hashVariations(variations);

		MetricsKey key{
			.Face = faceId,
			.Variations = variationHash,
			.Features = features,
			.Size = fontSize,
		};
		{
			std::scoped_lock lock{metricsCacheMutex};
			if (auto it = metricsCache.find(key); it != metricsCache.end())
			{
				return it->second;
			}
		}

		auto font = FontFor(face, faceId, variations);
		uint32_t upem = hb_face_get_upem(face);
		if (upem == 0)
		{
			upem = 1000;
		}
		float scale = fontSize / static_cast<float>(upem);

		FontMetrics vert = metricsFor(font.get(), upem);
		out.NormalLineHeight = static_cast<float>(
								   vert.Ascender + vert.Descender + vert.LineGap
							   ) *
							   scale;
		out.LineHeight = out.NormalLineHeight;

		hb_position_t position = 0;
		if (hb_ot_metrics_get_position(
				font.get(),
				HB_OT_METRICS_TAG_X_HEIGHT,
				&position
			) != 0)
		{
			out.XHeight = static_cast<float>(position) * scale;
		}
		if (hb_ot_metrics_get_position(
				font.get(),
				HB_OT_METRICS_TAG_CAP_HEIGHT,
				&position
			) != 0)
		{
			out.CapHeight = static_cast<float>(position) * scale;
		}

		hb_codepoint_t glyph = 0;
		if (hb_font_get_nominal_glyph(font.get(), 0x30, &glyph) != 0)
		{
			out.ZeroAdvance = static_cast<float>(
								  hb_font_get_glyph_h_advance(font.get(), glyph)
							  ) *
							  scale;
		}
		if (hb_font_get_nominal_glyph(font.get(), 0x6C34, &glyph) != 0)
		{
			out.IdeographicAdvance =
				static_cast<float>(
					hb_font_get_glyph_h_advance(font.get(), glyph)
				) *
				scale;
		}

		{
			std::scoped_lock lock{metricsCacheMutex};
			metricsCache.emplace(key, out);
		}
		return out;
	}
}

namespace mocca::mtext
{
	auto TextLine::XOffset(float boxWidth, styles::TextAlignment align) const
		-> float
	{
		bool rtl = (BaseLevel & 1) != 0;

		switch (align)
		{
		case styles::TextAlignment::Start:
			return rtl ? boxWidth - Width : 0;
		case styles::TextAlignment::End:
			return rtl ? 0 : boxWidth - Width;
		case styles::TextAlignment::Left:
			return 0;
		case styles::TextAlignment::Right:
			return boxWidth - Width;
		case styles::TextAlignment::Center:
			return (boxWidth - Width) * 0.5F;
		case styles::TextAlignment::Justify:
		case styles::TextAlignment::MatchParent:
		default:
			return 0;
		}
	}
}
