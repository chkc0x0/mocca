#pragma once
#include "core/Api.h"
#include "gfx/ImageDecoder.h"
#include <cstddef>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace mocca::gfx
{
	class mc_api ImageDecoderRegistry
	{
	public:
		static void EnsureBuiltins();

		static void Register(std::unique_ptr<ImageDecoder> decoder);

		[[nodiscard]] static auto
		Probe(std::span<const std::byte> data, ImageInfo& out) -> bool;

		static constexpr std::size_t ProbeBytes =
			static_cast<const std::size_t>(64U * 1024U);

		[[nodiscard]] static auto ReadFilePrefix(const std::string& path)
			-> std::vector<std::byte>;

		[[nodiscard]] static auto
		ProbeFile(const std::string& path, ImageInfo& out) -> bool;

		static auto Decode(std::span<const std::byte> data, DecodedImage& out)
			-> bool;
		static auto DecodeProgressive(
			std::span<const std::byte> data,
			const ChunkFn& onChunk
		) -> bool;

		static auto DecodeFile(const std::string& path, DecodedImage& out)
			-> bool;

	private:
		static std::vector<std::unique_ptr<ImageDecoder>> decoders;
	};
}
