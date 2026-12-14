#include "skia/SkiaRenderDevice.h"
#include "core/Application.h"
#include "core/Logger.h"
#include "core/Surface.h"
#include "gfx/FramePacket.h"
#include "gfx/RenderTarget.h"
#include "gfx/TextureCache.h"
#include "platform/PlatformSurface.h"
#include "text/FontRegistry.h"
#include "utils/Math.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>
#include "include/core/SkCanvas.h"
#include "include/core/SkColor.h"
#include "include/core/SkColorSpace.h"
#include "include/core/SkData.h"
#include "include/core/SkFont.h"
#include "include/core/SkFontArguments.h"
#include "include/core/SkFontMgr.h"
#include "include/core/SkFourByteTag.h"
#include "include/core/SkFontTypes.h"
#include "include/core/SkImage.h"
#include "include/core/SkMatrix.h"
#include "include/core/SkPaint.h"
#include "include/core/SkPath.h"
#include "include/core/SkPathBuilder.h"
#include "include/core/SkPixmap.h"
#include "include/core/SkRRect.h"
#include "include/core/SkSamplingOptions.h"
#include "include/core/SkStream.h"
#include "include/core/SkSurface.h"
#include "include/core/SkTextBlob.h"
#include "include/core/SkTypeface.h"
#include "include/ports/SkFontMgr_data.h"
#include "include/gpu/ganesh/GrBackendSurface.h"
#include "include/gpu/ganesh/GrDirectContext.h"
#include "include/gpu/ganesh/GrTypes.h"
#include "include/gpu/ganesh/SkSurfaceGanesh.h"
#include "include/gpu/ganesh/gl/GrGLBackendSurface.h"
#include "include/gpu/ganesh/gl/GrGLDirectContext.h"
#include "include/gpu/ganesh/gl/GrGLInterface.h"
#include "include/gpu/ganesh/gl/GrGLTypes.h"

namespace mocca::backends
{
	const SkSurfaceProps props(0, kUnknown_SkPixelGeometry, 0.2F, 1.2F);

	constexpr GrGLenum GlRgba8 = 0x8058;

	struct TypefaceKey
	{
		mocca::mtext::FontFaceId Face = SIZE_MAX;
		size_t Variations = 0;

		auto operator==(const TypefaceKey&) const -> bool = default;
	};

	struct TypefaceKeyHash
	{
		auto operator()(const TypefaceKey& key) const -> size_t
		{
			size_t h = std::hash<size_t>{}(key.Face);
			h ^= key.Variations + 0x9E3779B97F4A7C15ULL + (h << 6) + (h >> 2);
			return h;
		}
	};

	auto toSkRect(const mocca::Rectangle& r) -> SkRect
	{
		return SkRect::MakeXYWH(r.X, r.Y, r.Width, r.Height);
	}

	auto toSkRRect(const mocca::RRect& r) -> SkRRect
	{
		SkVector radii[4] = {
			{r.Radii.TopLeft, r.Radii.TopLeft},
			{r.Radii.TopRight, r.Radii.TopRight},
			{r.Radii.BottomRight, r.Radii.BottomRight},
			{r.Radii.BottomLeft, r.Radii.BottomLeft},
		};

		SkRRect out;
		out.setRectRadii(toSkRect(r.Rect), radii);
		return out;
	}

	auto toSkColor(const gfx::Paint& paint) -> SkColor
	{
		float a = (static_cast<float>(paint.Color.A) / 255.0F) *
				  std::clamp(paint.Opacity, 0.0F, 1.0F);
		auto alpha = static_cast<U8CPU>(
			std::lround(std::clamp(a, 0.0F, 1.0F) * 255.0F)
		);
		return SkColorSetARGB(
			alpha,
			paint.Color.R,
			paint.Color.G,
			paint.Color.B
		);
	}

	auto toSkPaint(const gfx::Paint& paint, bool antiAlias) -> SkPaint
	{
		SkPaint sk;
		sk.setAntiAlias(antiAlias && paint.AntiAlias);
		sk.setColor(toSkColor(paint));
		sk.setStrokeWidth(paint.StrokeWidth);
		sk.setStrokeMiter(paint.MiterLimit);

		switch (paint.Style)
		{
		case gfx::PaintStyle::Stroke:
			sk.setStyle(SkPaint::kStroke_Style);
			break;
		case gfx::PaintStyle::FillAndStroke:
			sk.setStyle(SkPaint::kStrokeAndFill_Style);
			break;
		case gfx::PaintStyle::Fill:
		default:
			sk.setStyle(SkPaint::kFill_Style);
			break;
		}

		switch (paint.Cap)
		{
		case gfx::StrokeCap::Round:
			sk.setStrokeCap(SkPaint::kRound_Cap);
			break;
		case gfx::StrokeCap::Square:
			sk.setStrokeCap(SkPaint::kSquare_Cap);
			break;
		case gfx::StrokeCap::Butt:
		default:
			sk.setStrokeCap(SkPaint::kButt_Cap);
			break;
		}

		switch (paint.Join)
		{
		case gfx::StrokeJoin::Round:
			sk.setStrokeJoin(SkPaint::kRound_Join);
			break;
		case gfx::StrokeJoin::Bevel:
			sk.setStrokeJoin(SkPaint::kBevel_Join);
			break;
		case gfx::StrokeJoin::Miter:
		default:
			sk.setStrokeJoin(SkPaint::kMiter_Join);
			break;
		}

		return sk;
	}

	auto toSkPath(const gfx::Path& path) -> SkPath
	{
		SkPathBuilder out(
			path.Fill == gfx::FillType::EvenOdd ? SkPathFillType::kEvenOdd
												: SkPathFillType::kWinding
		);

		for (const auto& point : path.Segments())
		{
			switch (point.Verb)
			{
			case gfx::PathVerb::Move:
				out.moveTo(point.P[0].X, point.P[0].Y);
				break;
			case gfx::PathVerb::Line:
				out.lineTo(point.P[0].X, point.P[0].Y);
				break;
			case gfx::PathVerb::Quad:
				out.quadTo(
					point.P[0].X,
					point.P[0].Y,
					point.P[1].X,
					point.P[1].Y
				);
				break;
			case gfx::PathVerb::Cubic:
				out.cubicTo(
					point.P[0].X,
					point.P[0].Y,
					point.P[1].X,
					point.P[1].Y,
					point.P[2].X,
					point.P[2].Y
				);
				break;
			case gfx::PathVerb::Close:
				out.close();
				break;
			}
		}

		return out.detach();
	}

	auto toSkMatrix(const gfx::Matrix& m) -> SkMatrix
	{
		SkMatrix out;
		out.setAll(
			m.M[0],
			m.M[1],
			m.M[2],
			m.M[3],
			m.M[4],
			m.M[5],
			0.0F,
			0.0F,
			1.0F
		);
		return out;
	}

	auto makeImage(const gfx::Texture& src) -> sk_sp<SkImage>
	{
		if (src.Pixels.Empty() || src.Desc.Width == 0 || src.Desc.Height == 0)
		{
			return nullptr;
		}

		const auto* data = src.Pixels.Data();
		auto width = static_cast<int>(src.Desc.Width);
		auto height = static_cast<int>(src.Desc.Height);
		auto rowBytes = static_cast<size_t>(src.Desc.Width) *
						gfx::bytesPerPixel(src.Desc.Format);

		SkImageInfo info;
		switch (src.Desc.Format)
		{
		case gfx::TextureFormat::RGBA8:
			info = SkImageInfo::Make(
				width,
				height,
				kRGBA_8888_SkColorType,
				kUnpremul_SkAlphaType,
				SkColorSpace::MakeSRGB()
			);
			return SkImages::RasterFromPixmapCopy(
				SkPixmap(info, data, rowBytes)
			);
		case gfx::TextureFormat::RGB8:
		{
			std::vector<std::byte> rgba(
				static_cast<size_t>(width) * static_cast<size_t>(height) * 4
			);
			for (size_t i = 0; i < static_cast<size_t>(width) * height; i++)
			{
				rgba[(i * 4) + 0] = data[(i * 3) + 0];
				rgba[(i * 4) + 1] = data[(i * 3) + 1];
				rgba[(i * 4) + 2] = data[(i * 3) + 2];
				rgba[(i * 4) + 3] = static_cast<std::byte>(0xFF);
			}
			SkImageInfo wide = SkImageInfo::Make(
				width,
				height,
				kRGBA_8888_SkColorType,
				kPremul_SkAlphaType,
				SkColorSpace::MakeSRGB()
			);
			return SkImages::RasterFromPixmapCopy(
				SkPixmap(wide, rgba.data(), rowBytes * 4 / 3)
			);
		}
		case gfx::TextureFormat::Alpha8:
			info = SkImageInfo::Make(
				width,
				height,
				kAlpha_8_SkColorType,
				kPremul_SkAlphaType
			);
			return SkImages::RasterFromPixmapCopy(
				SkPixmap(info, data, rowBytes)
			);
		}

		return nullptr;
	}

	class SkiaTextureCache final : public mocca::gfx::TextureCache
	{
	public:
		using mocca::gfx::TextureCache::TextureCache;

		~SkiaTextureCache() override
		{
			Shutdown();
		}

		[[nodiscard]] auto Image(uintptr_t handle) const -> const SkImage*
		{
			auto found = _images.find(handle);
			return found != _images.end() ? found->second.get() : nullptr;
		}

	protected:
		auto CreateImpl(const mocca::gfx::Texture& src) -> uintptr_t override
		{
			auto image = makeImage(src);
			if (image == nullptr)
			{
				return 0;
			}

			auto handle = _next++;
			_images.emplace(handle, std::move(image));
			return handle;
		}

		void
		UpdateImpl(uintptr_t handle, const mocca::gfx::Texture& src) override
		{
			auto image = makeImage(src);
			if (image == nullptr)
			{
				return;
			}

			_images[handle] = std::move(image);
		}

		void DestroyImpl(uintptr_t handle) override
		{
			_images.erase(handle);
		}

	private:
		std::unordered_map<uintptr_t, sk_sp<SkImage>> _images;
		uintptr_t _next = 1;
	};

	struct SkiaRenderer::Impl
	{
		Impl(mocca::gfx::RenderTarget& target, const SkiaDeviceDesc& desc)
			: Target(&target), Desc(desc)
		{
		}

		~Impl()
		{
			_teardown();
		}

		auto Render(const mocca::gfx::FramePacket& frame) -> void
		{
			if (Target == nullptr)
			{
				return;
			}

			if (_texCache == nullptr && mocca::Application::main != nullptr)
			{
				_texCache = std::make_unique<SkiaTextureCache>(
					mocca::Application::main->Textures(),
					Target->Textures()
				);
			}

			if (_texCache != nullptr)
			{
				_texCache->Sync(frame.Textures);
			}

			auto* canvas = _beginSurface(frame);
			if (canvas == nullptr)
			{
				return;
			}

			canvas->save();
			_baseScale = {.fX = frame.Scale.X, .fY = frame.Scale.Y};
			canvas->scale(frame.Scale.X, frame.Scale.Y);
			canvas->clipRect(
				SkRect::MakeWH(frame.ViewportSize.X, frame.ViewportSize.Y),
				SkClipOp::kIntersect,
				true
			);

			for (const auto& cmd : frame.Commands)
			{
				_draw(canvas, cmd);
			}

			canvas->restore();
			_endSurface();
		}

	private:
		auto _beginSurface(const mocca::gfx::FramePacket& frame) -> SkCanvas*
		{
			auto* plat = &Target->GetPlatform();
			auto fb = plat->FramebufferSize();

			int w = fb.X;
			int h = fb.Y;
			if (w <= 0 || h <= 0)
			{
				w = static_cast<int>(
					std::lround(frame.ViewportSize.X * frame.Scale.X)
				);
				h = static_cast<int>(
					std::lround(frame.ViewportSize.Y * frame.Scale.Y)
				);
			}
			if (w <= 0 || h <= 0)
			{
				return nullptr;
			}

			if (Desc.Surface == SkiaSurfaceKind::Ganesh)
			{
				if (_ensureGanesh(w, h) == false)
				{
					return nullptr;
				}
			}
			else if (_ensureRaster(w, h) == false)
			{
				return nullptr;
			}

			if (_surface == nullptr)
			{
				return nullptr;
			}

			auto* canvas = _surface->getCanvas();
			if (Desc.Surface == SkiaSurfaceKind::Raster)
			{
				canvas->clear(SK_ColorBLACK);
			}

			return canvas;
		}

		auto _ensureGanesh(int w, int h) -> bool
		{
			if (_gr == nullptr)
			{
				auto interface = GrGLMakeNativeInterface();
				if (interface == nullptr)
				{
					mc_error(
						mocca::ErrorCode::InvalidState,
						"skia: could not create a native GL interface"
					);
					return false;
				}

				_gr = GrDirectContexts::MakeGL(interface);
				if (_gr == nullptr)
				{
					mc_error(
						mocca::ErrorCode::InvalidState,
						"skia: could not create a GL direct context"
					);
					return false;
				}
			}

			if (_surface != nullptr && w == _width && h == _height)
			{
				return true;
			}

			GrGLFramebufferInfo fbInfo{};
			fbInfo.fFBOID = 0;
			fbInfo.fFormat = GlRgba8;

			auto renderTarget = GrBackendRenderTargets::MakeGL(
				w,
				h,
				std::max(Desc.SampleCount, 0),
				8,
				fbInfo
			);

			_surface = SkSurfaces::WrapBackendRenderTarget(
				_gr.get(),
				renderTarget,
				kBottomLeft_GrSurfaceOrigin,
				kRGBA_8888_SkColorType,
				SkColorSpace::MakeSRGB(),
				&props
			);

			if (_surface == nullptr)
			{
				mc_error(
					mocca::ErrorCode::InvalidState,
					"skia: could not wrap the GL back buffer ({}x{})",
					w,
					h
				);
				_gr.reset();
				return false;
			}

			_width = w;
			_height = h;
			return true;
		}

		auto _ensureRaster(int w, int h) -> bool
		{
			if (_surface != nullptr && w == _width && h == _height)
			{
				return true;
			}

			_surface = SkSurfaces::Raster(
				SkImageInfo::Make(
					w,
					h,
					kRGBA_8888_SkColorType,
					kPremul_SkAlphaType,
					SkColorSpace::MakeSRGB()
				),
				&props
			);

			if (_surface == nullptr)
			{
				return false;
			}

			_width = w;
			_height = h;
			return true;
		}

		void _endSurface()
		{
			if (_surface == nullptr)
			{
				return;
			}

			if (Desc.Surface == SkiaSurfaceKind::Ganesh)
			{
				if (_gr != nullptr)
				{
					_gr->flushAndSubmit();
				}
				return;
			}

			SkPixmap pixmap;
			if (!_surface->peekPixels(&pixmap))
			{
				return;
			}

			if (auto* plat = &Target->GetPlatform())
			{
				auto stride = static_cast<int>(pixmap.rowBytes());
				auto bytes = static_cast<size_t>(stride) *
							 static_cast<size_t>(pixmap.height());
				plat->PresentRaster(
					{reinterpret_cast<const std::byte*>(pixmap.addr()), bytes},
					pixmap.width(),
					pixmap.height(),
					stride
				);
			}
		}

		void _teardown()
		{
			_texCache.reset();
			_surface.reset();
			_gr.reset();
			_typefaces.clear();
		}

		auto _typeface(
			mocca::mtext::FontFaceId id,
			const mocca::mtext::FontVariationList& variations
		) -> sk_sp<SkTypeface>
		{
			TypefaceKey key{
				.Face = id,
				.Variations =
					std::hash<mocca::mtext::FontVariationList>{}(variations),
			};

			auto found = _typefaces.find(key);
			if (found != _typefaces.end())
			{
				return found->second;
			}

			sk_sp<SkTypeface> typeface;

			if (mocca::Application::main != nullptr &&
				id != static_cast<mocca::mtext::FontFaceId>(SIZE_MAX))
			{
				const auto& entry = mocca::Application::main->Fonts().Entry(id);

				sk_sp<SkData> data;
				if (const auto* path = std::get_if<std::string>(&entry.Source))
				{
					data = SkData::MakeFromFileName(path->c_str());
				}
				else if (
					const auto* mem =
						std::get_if<mocca::mtext::FontMemorySource>(
							&entry.Source
						)
				)
				{
					if (!mem->Data.empty())
					{
						data = SkData::MakeWithCopy(
							mem->Data.data(),
							mem->Data.size()
						);
					}
				}

				if (data != nullptr)
				{
					sk_sp<SkData> one[1] = {data};
					auto manager = SkFontMgr_New_Custom_Data(
						SkSpan<sk_sp<SkData>>(one, 1)
					);
					if (manager != nullptr)
					{
						std::vector<
							SkFontArguments::VariationPosition::Coordinate>
							coords;
						coords.reserve(variations.Axes.size());
						for (const auto& axis : variations.Axes)
						{
							coords.push_back(
								SkFontArguments::VariationPosition::Coordinate{
									.axis =
										static_cast<SkFourByteTag>(axis.Tag),
									.value = axis.Value,
								}
							);
						}

						if (coords.empty())
						{
							typeface = manager->makeFromData(
								data,
								static_cast<int>(entry.Desc.FaceIndex)
							);
						}
						else
						{
							SkFontArguments args;
							args.setCollectionIndex(
								static_cast<int>(entry.Desc.FaceIndex)
							);
							args.setVariationDesignPosition(
								SkFontArguments::VariationPosition{
									.coordinates = coords.data(),
									.coordinateCount =
										static_cast<int>(coords.size()),
								}
							);

							typeface = manager->makeFromStream(
								SkMemoryStream::Make(data),
								args
							);
						}
					}
				}
			}

			if (typeface == nullptr)
			{
				typeface = SkTypeface::MakeEmpty();
			}

			_typefaces.emplace(key, typeface);
			return typeface;
		}

		void _drawText(SkCanvas* canvas, const gfx::cmds::DrawTextCmd& cmd)
		{
			if (cmd.Layout == nullptr)
			{
				return;
			}

			const auto& layout = *cmd.Layout;
			SkPaint paint = toSkPaint(cmd.Paint, Desc.AntiAlias);
			paint.setStyle(SkPaint::kFill_Style);

			bool atRest = !cmd.Animating;

			for (const auto& line : layout.Lines)
			{
				float lineX = cmd.Position.X +
							  line.XOffset(cmd.BoxWidth, cmd.Align);
				float baselineY = cmd.Position.Y + line.Baseline;

				SkTextBlobBuilder builder;
				bool any = false;

				for (uint32_t r = line.RunBegin; r < line.RunEnd; r++)
				{
					const auto& run = layout.Runs[r];
					if (run.Glyphs.empty())
					{
						continue;
					}

					auto typeface = _typeface(run.Face, run.Variations);
					if (typeface == nullptr)
					{
						continue;
					}

					float size = run.Size > 0.0F ? run.Size : layout.FontSize;
					SkFont font(typeface, size);
					font.setEdging(SkFont::Edging::kAntiAlias);
					font.setSubpixel(true);
					font.setLinearMetrics(true);
					font.setBaselineSnap(atRest);
					font.setHinting(
						atRest ? SkFontHinting::kSlight : SkFontHinting::kNone
					);

					auto& buffer = builder.allocRunPos(
						font,
						static_cast<int>(run.Glyphs.size())
					);

					auto* points = buffer.points();
					for (size_t g = 0; g < run.Glyphs.size(); g++)
					{
						const auto& glyph = run.Glyphs[g];
						buffer.glyphs[g] = static_cast<SkGlyphID>(
							glyph.GlyphId
						);

						points[g] = SkPoint::Make(
							run.X + glyph.X + glyph.XOffset,
							-glyph.YOffset
						);
					}

					any = true;
				}

				if (any)
				{
					if (auto blob = builder.make())
					{
						canvas->drawTextBlob(blob, lineX, baselineY, paint);
					}
				}
			}
		}

		void _drawImage(SkCanvas* canvas, const gfx::cmds::DrawImageCmd& cmd)
		{
			if (_texCache == nullptr)
			{
				return;
			}

			const auto* image = _texCache->Image(
				_texCache->Handle(cmd.Texture)
			);
			if (image == nullptr)
			{
				return;
			}

			SkPaint paint;
			paint.setAntiAlias(Desc.AntiAlias);
			paint.setAlphaf(std::clamp(cmd.Paint.Opacity, 0.0F, 1.0F));

			SkSamplingOptions sampling(
				cmd.Sampling.Filter == gfx::Sampling::Filter::Nearest
					? SkFilterMode::kNearest
					: SkFilterMode::kLinear
			);

			auto src = SkRect::MakeWH(
				static_cast<SkScalar>(image->width()),
				static_cast<SkScalar>(image->height())
			);
			auto dst = toSkRect(cmd.Dst.Rect);

			if (cmd.Dst.Radii.HasRadius())
			{
				canvas->save();
				canvas->clipRRect(
					toSkRRect(cmd.Dst),
					SkClipOp::kIntersect,
					Desc.AntiAlias
				);
				canvas->drawImageRect(
					image,
					src,
					dst,
					sampling,
					&paint,
					SkCanvas::kFast_SrcRectConstraint
				);
				canvas->restore();
				return;
			}

			canvas->drawImageRect(
				image,
				src,
				dst,
				sampling,
				&paint,
				SkCanvas::kFast_SrcRectConstraint
			);
		}

		void _draw(SkCanvas* canvas, const gfx::cmds::DrawCommand& command)
		{
			std::visit(
				[this, canvas](const auto& cmd) -> void
				{
					using T = std::decay_t<decltype(cmd)>;

					if constexpr (std::is_same_v<T, gfx::cmds::DrawRectCmd>)
					{
						canvas->drawRect(
							toSkRect(cmd.Rect),
							toSkPaint(cmd.Paint, Desc.AntiAlias)
						);
					}
					else if constexpr (
						std::is_same_v<T, gfx::cmds::DrawRRectCmd>
					)
					{
						canvas->drawRRect(
							toSkRRect(cmd.Rect),
							toSkPaint(cmd.Paint, Desc.AntiAlias)
						);
					}
					else if constexpr (
						std::is_same_v<T, gfx::cmds::DrawDRRectCmd>
					)
					{
						auto paint = toSkPaint(cmd.Paint, Desc.AntiAlias);
						if (cmd.Inner.IsEmpty())
						{
							canvas->drawRRect(toSkRRect(cmd.Outer), paint);
						}
						else
						{
							canvas->drawDRRect(
								toSkRRect(cmd.Outer),
								toSkRRect(cmd.Inner),
								paint
							);
						}
					}
					else if constexpr (
						std::is_same_v<T, gfx::cmds::DrawOvalCmd>
					)
					{
						canvas->drawOval(
							toSkRect(cmd.Rect),
							toSkPaint(cmd.Paint, Desc.AntiAlias)
						);
					}
					else if constexpr (
						std::is_same_v<T, gfx::cmds::DrawLineCmd>
					)
					{
						canvas->drawLine(
							cmd.P0.X,
							cmd.P0.Y,
							cmd.P1.X,
							cmd.P1.Y,
							toSkPaint(cmd.Paint, Desc.AntiAlias)
						);
					}
					else if constexpr (
						std::is_same_v<T, gfx::cmds::DrawPathCmd>
					)
					{
						canvas->drawPath(
							toSkPath(cmd.Geometry),
							toSkPaint(cmd.Paint, Desc.AntiAlias)
						);
					}
					else if constexpr (
						std::is_same_v<T, gfx::cmds::DrawImageCmd>
					)
					{
						_drawImage(canvas, cmd);
					}
					else if constexpr (
						std::is_same_v<T, gfx::cmds::DrawTextCmd>
					)
					{
						_drawText(canvas, cmd);
					}
					else if constexpr (std::is_same_v<T, gfx::cmds::SaveCmd>)
					{
						canvas->save();
					}
					else if constexpr (std::is_same_v<T, gfx::cmds::RestoreCmd>)
					{
						canvas->restore();
					}
					else if constexpr (std::is_same_v<T, gfx::cmds::ConcatCmd>)
					{
						canvas->concat(toSkMatrix(cmd.Matrix));
					}
					else if constexpr (
						std::is_same_v<T, gfx::cmds::ClipRectCmd>
					)
					{
						canvas->clipRect(
							toSkRect(cmd.Rect),
							cmd.Op == gfx::ClipOp::Difference
								? SkClipOp::kDifference
								: SkClipOp::kIntersect,
							Desc.AntiAlias
						);
					}
					else if constexpr (
						std::is_same_v<T, gfx::cmds::ClipRRectCmd>
					)
					{
						canvas->clipRRect(
							toSkRRect(cmd.Rect),
							cmd.Op == gfx::ClipOp::Difference
								? SkClipOp::kDifference
								: SkClipOp::kIntersect,
							Desc.AntiAlias
						);
					}
					else if constexpr (
						std::is_same_v<T, gfx::cmds::ClipPathCmd>
					)
					{
						canvas->clipPath(
							toSkPath(cmd.Geometry),
							cmd.Op == gfx::ClipOp::Difference
								? SkClipOp::kDifference
								: SkClipOp::kIntersect,
							Desc.AntiAlias
						);
					}
				},
				command
			);
		}

		mocca::gfx::RenderTarget* Target = nullptr;
		SkiaDeviceDesc Desc;
		SkVector _baseScale{1.0F, 1.0F};
		sk_sp<GrDirectContext> _gr;
		sk_sp<SkSurface> _surface;
		std::unique_ptr<SkiaTextureCache> _texCache;
		std::unordered_map<TypefaceKey, sk_sp<SkTypeface>, TypefaceKeyHash>
			_typefaces;
		int _width = 0;
		int _height = 0;
	};

	SkiaRenderDevice::SkiaRenderDevice(SkiaDeviceDesc desc) : _desc(desc)
	{
	}

	SkiaRenderDevice::~SkiaRenderDevice() = default;

	auto SkiaRenderDevice::Requirements() const
		-> mocca::gfx::GraphicsRequirements
	{
		if (_desc.Surface == SkiaSurfaceKind::Raster)
		{
			return {
				.Api = mocca::gfx::GraphicsApi::Software,
				.Major = 0,
				.Minor = 0,
				.Flags = 0,
			};
		}

		return {
			.Api = mocca::gfx::GraphicsApi::OpenGL,
			.Major = 3,
			.Minor = 3,
			.Flags = mocca::gfx::GraphicsFlags::Core,
		};
	}

	auto SkiaRenderDevice::Capabilities() const -> mocca::gfx::Capabilities
	{
		using mocca::gfx::bits;
		using mocca::gfx::Feature;

		return {
			.Features = bits(Feature::Paths) | bits(Feature::StrokedPaths) |
						bits(Feature::Ovals) | bits(Feature::Lines) |
						bits(Feature::RoundedRects) | bits(Feature::DRRects) |
						bits(Feature::ClipRect) | bits(Feature::ClipRRect) |
						bits(Feature::ClipPath) | bits(Feature::ImageSampling) |
						bits(Feature::ImageRounded) | bits(Feature::Text) |
						bits(Feature::Opacity) | bits(Feature::Transforms),
			.MaxTextureSize = 16384,
			.MaxPathPoints = 0,
			.TextureFormats =
				1U << static_cast<uint32_t>(mocca::gfx::TextureFormat::RGBA8),
		};
	}

	auto SkiaRenderDevice::CreateRenderer(mocca::gfx::RenderTarget& target)
		-> std::unique_ptr<mocca::gfx::Renderer>
	{
		return std::make_unique<SkiaRenderer>(target, _desc);
	}

	SkiaRenderer::SkiaRenderer(
		mocca::gfx::RenderTarget& target,
		const SkiaDeviceDesc& desc
	)
		: _impl(std::make_unique<Impl>(target, desc))
	{
	}

	SkiaRenderer::~SkiaRenderer() = default;

	auto SkiaRenderer::Capabilities() const -> const mocca::gfx::Capabilities&
	{
		using mocca::gfx::bits;
		using mocca::gfx::Feature;

		static const mocca::gfx::Capabilities Caps{
			.Features = bits(Feature::Paths) | bits(Feature::StrokedPaths) |
						bits(Feature::Ovals) | bits(Feature::Lines) |
						bits(Feature::RoundedRects) | bits(Feature::DRRects) |
						bits(Feature::ClipRect) | bits(Feature::ClipRRect) |
						bits(Feature::ClipPath) | bits(Feature::ImageSampling) |
						bits(Feature::ImageRounded) | bits(Feature::Text) |
						bits(Feature::Opacity) | bits(Feature::Transforms),
			.MaxTextureSize = 16384,
			.MaxPathPoints = 0,
			.TextureFormats =
				1U << static_cast<uint32_t>(mocca::gfx::TextureFormat::RGBA8),
		};
		return Caps;
	}

	void SkiaRenderer::Render(const mocca::gfx::FramePacket& frame)
	{
		_impl->Render(frame);
	}

	auto createSkiaRenderDevice(const SkiaDeviceDesc& desc)
		-> std::unique_ptr<mocca::gfx::RenderDevice>
	{
		return std::make_unique<SkiaRenderDevice>(desc);
	}
}
