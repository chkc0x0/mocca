#pragma once
#include "gfx/TextureRegistry.h"
#include <cstdint>
#include <memory>

namespace mocca
{
	class PlatformSurface;
	class Surface;
}

namespace mocca::gfx
{
	class RenderDevice;
	class Renderer;

	class RenderTarget
	{
	public:
		RenderTarget(
			Surface& owner,
			PlatformSurface& platform,
			TextureRegistry& textures
		);
		~RenderTarget();

		RenderTarget(const RenderTarget&) = delete;
		auto operator=(const RenderTarget&) -> RenderTarget& = delete;

		[[nodiscard]] auto GetSurface() const -> Surface&;
		[[nodiscard]] auto GetPlatform() const -> PlatformSurface&;

		[[nodiscard]] auto Textures() const -> TextureRegistry::SubscriberId;
		[[nodiscard]] auto GetRenderer() const -> Renderer*;

		auto EnsureRenderer(RenderDevice& device) -> Renderer*;

		void Release();

		std::uint64_t ReportedFeatures = 0;

	private:
		Surface* _owner = nullptr;
		PlatformSurface* _platform = nullptr;
		TextureRegistry* _textures = nullptr;
		TextureRegistry::SubscriberId _sub = 0;
		std::unique_ptr<Renderer> _renderer;
	};
}
