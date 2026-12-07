#pragma once
#include "gfx/Texture.h"
#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <string_view>

namespace mocca::gfx
{
	struct ImageInfo
	{
		uint32_t Width = 0;
		uint32_t Height = 0;
	};

	struct DecodedImage
	{
		uint32_t Width = 0;
		uint32_t Height = 0;
		TextureFormat Format = TextureFormat::RGBA8;
		PixelBuffer Pixels;
	};

	struct ImageChunk
	{
		uint32_t Width = 0;
		uint32_t Height = 0;
		TextureFormat Format = TextureFormat::RGBA8;
		PixelBuffer Pixels;
		uint32_t Quality = 0;
		bool Final = false;
	};

	using ChunkFn = std::function<bool(ImageChunk&&)>;

	class ImageDecoder
	{
	public:
		virtual ~ImageDecoder() = default;

		[[nodiscard]] virtual auto Name() const -> std::string_view = 0;

		[[nodiscard]] virtual auto Probe(
			std::span<const std::byte> data,
			ImageInfo& out
		) const -> bool = 0;

		virtual auto Decode(
			std::span<const std::byte> data,
			DecodedImage& out
		) const -> bool = 0;

		[[nodiscard]] virtual auto DecodeProgressive(
			std::span<const std::byte> data,
			const ChunkFn& onChunk
		) const -> bool;
	};
}
