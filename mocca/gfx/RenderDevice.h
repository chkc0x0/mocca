#pragma once
#include "GfxTypes.h"
#include "gfx/Capabilities.h"
#include <memory>

namespace mocca::gfx
{
	class Renderer;
	class RenderTarget;
	struct FramePacket;

	class RenderDevice
	{
	public:
		virtual ~RenderDevice() = default;

		[[nodiscard]] virtual auto Requirements() const
			-> GraphicsRequirements = 0;

		// called once at app start, before any renderer is created
		virtual auto Initialize() -> bool
		{
			return true;
		};

		[[nodiscard]] virtual auto Capabilities() const -> gfx::Capabilities
		{
			return {};
		}

		virtual auto CreateRenderer(RenderTarget& target)
			-> std::unique_ptr<Renderer> = 0;
	};

	class Renderer
	{
	public:
		virtual ~Renderer() = default;

		[[nodiscard]] virtual auto Capabilities() const
			-> const Capabilities& = 0;

		virtual void Render(const FramePacket& frame) = 0;
	};
}
