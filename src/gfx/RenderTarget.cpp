#include "gfx/RenderTarget.h"
#include "core/Logger.h"
#include "gfx/RenderDevice.h"
#include "platform/PlatformSurface.h"

namespace mocca::gfx
{
	RenderTarget::RenderTarget(
		Surface& owner,
		PlatformSurface& platform,
		TextureRegistry& textures
	)
		: _owner(&owner), _platform(&platform), _textures(&textures)
	{
		Surface* served[1] = {&owner};
		_sub = textures.Subscribe(served);
	}

	RenderTarget::~RenderTarget()
	{
		Release();
		_textures->Unsubscribe(_sub);
	}

	auto RenderTarget::GetSurface() const -> Surface&
	{
		return *_owner;
	}

	auto RenderTarget::GetPlatform() const -> PlatformSurface&
	{
		return *_platform;
	}

	auto RenderTarget::Textures() const -> TextureRegistry::SubscriberId
	{
		return _sub;
	}

	auto RenderTarget::GetRenderer() const -> Renderer*
	{
		return _renderer.get();
	}

	auto RenderTarget::EnsureRenderer(RenderDevice& device) -> Renderer*
	{
		if (_renderer == nullptr)
		{
			_renderer = device.CreateRenderer(*this);
		}

		return _renderer.get();
	}

	void RenderTarget::Release()
	{
		if (_renderer == nullptr)
		{
			return;
		}

		_platform->BeginFrame();
		_renderer.reset();
	}
}
