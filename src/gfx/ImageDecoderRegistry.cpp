#include "gfx/ImageDecoderRegistry.h"
#include "gfx/ImageDecoder.h"
#include "gfx/StbImageDecoder.h"
#include "utils/Metrics.h"
#include "utils/ScopedProfiler.h"
#include <fstream>
#include <mutex>

namespace mocca::gfx
{
	std::vector<std::unique_ptr<ImageDecoder>> ImageDecoderRegistry::decoders;

	void ImageDecoderRegistry::EnsureBuiltins()
	{
		static std::once_flag once;
		std::call_once(
			once,
			[]() -> void { Register(std::make_unique<StbImageDecoder>()); }
		);
	}

	void ImageDecoderRegistry::Register(std::unique_ptr<ImageDecoder> decoder)
	{
		decoders.insert(decoders.begin(), std::move(decoder));
	}

	auto ImageDecoderRegistry::ReadFilePrefix(const std::string& path)
		-> std::vector<std::byte>
	{
		std::ifstream file(path, std::ios::binary);
		if (!file)
		{
			return {};
		}

		std::vector<std::byte> head(ProbeBytes);
		file.read(
			reinterpret_cast<char*>(head.data()),
			static_cast<std::streamsize>(head.size())
		);

		head.resize(static_cast<std::size_t>(file.gcount()));
		return head;
	}

	auto ImageDecoderRegistry::ProbeFile(
		const std::string& path,
		ImageInfo& out
	) -> bool
	{
		auto head = ReadFilePrefix(path);
		return !head.empty() && Probe(head, out);
	}

	auto ImageDecoderRegistry::Probe(
		std::span<const std::byte> data,
		ImageInfo& out
	) -> bool
	{
		for (const auto& decoder : decoders)
		{
			if (decoder->Probe(data, out))
			{
				return true;
			}
		}

		return false;
	}

	auto ImageDecoderRegistry::Decode(
		std::span<const std::byte> data,
		DecodedImage& out
	) -> bool
	{
		mc_profileFunction();

		ImageInfo info;
		for (const auto& decoder : decoders)
		{
			if (decoder->Probe(data, info))
			{
				detail::Metrics::Scoped stage{
					detail::Metrics::Stage::ImageDecode
				};
				return decoder->Decode(data, out);
			}
		}

		return false;
	}

	auto ImageDecoderRegistry::DecodeProgressive(
		std::span<const std::byte> data,
		const ChunkFn& onChunk
	) -> bool
	{
		if (onChunk == nullptr)
		{
			return false;
		}

		ImageInfo info;
		for (const auto& decoder : decoders)
		{
			if (!decoder->Probe(data, info))
			{
				continue;
			}

			detail::Metrics::Scoped stage{detail::Metrics::Stage::ImageDecode};
			return decoder->DecodeProgressive(data, onChunk);
		}

		return false;
	}

	auto ImageDecoderRegistry::DecodeFile(
		const std::string& path,
		DecodedImage& out
	) -> bool
	{
		std::ifstream file(path, std::ios::binary | std::ios::ate);
		if (!file)
		{
			return false;
		}

		auto size = file.tellg();
		if (size <= 0)
		{
			return false;
		}

		std::vector<std::byte> data(static_cast<std::size_t>(size));
		file.seekg(0);
		file.read(reinterpret_cast<char*>(data.data()), size);
		if (!file)
		{
			return false;
		}

		return Decode(data, out);
	}
}
