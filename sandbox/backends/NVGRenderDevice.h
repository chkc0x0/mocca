#pragma once
#include "NVGTextureCache.h"
#include "gfx/RenderDevice.h"
#include "text/FontTypes.h"
#include <memory>
#include <span>
#include <unordered_map>

struct NVGcontext;

namespace sandbox
{
	class NVGRenderDevice : public mocca::gfx::RenderDevice
	{
	public:
		~NVGRenderDevice() override;

		[[nodiscard]] auto Requirements() const
			-> mocca::gfx::GraphicsRequirements override;

		auto CreateRenderer(
			mocca::Surface* surf,
			const mocca::gfx::GraphicsHandle& handle
		) -> std::unique_ptr<mocca::gfx::Renderer> override;
	};

	class NVGRenderer : public mocca::gfx::Renderer
	{
	public:
		NVGRenderer(
			mocca::Surface* surface,
			const mocca::gfx::GraphicsHandle& handle
		);
		~NVGRenderer() override;

		[[nodiscard]] auto Capabilities() const
			-> const mocca::gfx::Capabilities& override;

		void Render(const mocca::gfx::FrameInfo& frame) override;

	private:
		auto _fontIdFor(mocca::mtext::FontFaceId id) -> int;

		auto _isPending(const mocca::gfx::TextureId& id) const -> bool;

		std::span<const mocca::gfx::Texture* const> _textures;

		NVGcontext* _vg = nullptr;
		std::unique_ptr<NVGTextureCache> _texCache;
		std::unordered_map<mocca::mtext::FontFaceId, int> _fonts;
	};
}
