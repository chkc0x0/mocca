#include "gfx/ImageDecoder.h"

namespace mocca::gfx
{
	auto ImageDecoder::DecodeProgressive(
		std::span<const std::byte> data,
		const ChunkFn& onChunk
	) const -> bool
	{
		if (onChunk == nullptr)
		{
			return false;
		}

		DecodedImage image;
		if (!Decode(data, image))
		{
			return false;
		}

		ImageChunk chunk{
			.Width = image.Width,
			.Height = image.Height,
			.Format = image.Format,
			.Pixels = std::move(image.Pixels),
			.Quality = 0,
			.Final = true,
		};

		return onChunk(std::move(chunk));
	}
}
