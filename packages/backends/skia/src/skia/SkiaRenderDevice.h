#pragma once
#include "gfx/RenderDevice.h"
#include <memory>

namespace mocca::backends
{
	enum class SkiaSurfaceKind : uint8_t
	{
		Ganesh,
		Raster,
	};

	struct SkiaDeviceDesc
	{
		SkiaSurfaceKind Surface = SkiaSurfaceKind::Ganesh;
		bool AntiAlias = true;
		int SampleCount = 0;
	};

	class SkiaRenderDevice : public mocca::gfx::RenderDevice
	{
	public:
		explicit SkiaRenderDevice(SkiaDeviceDesc desc);
		~SkiaRenderDevice() override;

		[[nodiscard]] auto Requirements() const
			-> mocca::gfx::GraphicsRequirements override;

		[[nodiscard]] auto Capabilities() const
			-> mocca::gfx::Capabilities override;

		auto CreateRenderer(mocca::gfx::RenderTarget& target)
			-> std::unique_ptr<mocca::gfx::Renderer> override;

	private:
		SkiaDeviceDesc _desc;
	};

	class SkiaRenderer : public mocca::gfx::Renderer
	{
	public:
		SkiaRenderer(
			mocca::gfx::RenderTarget& target,
			const SkiaDeviceDesc& desc
		);
		~SkiaRenderer() override;

		[[nodiscard]] auto Capabilities() const
			-> const mocca::gfx::Capabilities& override;

		void Render(const mocca::gfx::FramePacket& frame) override;

	private:
		struct Impl;
		std::unique_ptr<Impl> _impl;
	};

	auto createSkiaRenderDevice(const SkiaDeviceDesc& desc = {})
		-> std::unique_ptr<mocca::gfx::RenderDevice>;
}
