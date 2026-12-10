#pragma once
#include "gfx/RenderDevice.h"
#include "text/FontTypes.h"
#include <memory>
#include <span>
#include <unordered_map>

namespace mocca::backends
{
	class SkiaRenderDevice : public mocca::gfx::RenderDevice
	{
	public:
		~SkiaRenderDevice() override;

		[[nodiscard]] auto Requirements() const
			-> mocca::gfx::GraphicsRequirements override;

		auto CreateRenderer(mocca::gfx::RenderTarget& target)
			-> std::unique_ptr<mocca::gfx::Renderer> override;
	};

	class SkiaRenderer : public mocca::gfx::Renderer
	{
	public:
		explicit SkiaRenderer(mocca::gfx::RenderTarget& target);
		~SkiaRenderer() override;

		[[nodiscard]] auto Capabilities() const
			-> const mocca::gfx::Capabilities& override;

		void Render(const mocca::gfx::FramePacket& frame) override;

	private:
	};
}
