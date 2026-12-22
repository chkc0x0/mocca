#pragma once
#include "core/Surface.h"
#include "input/InputTypes.h"
#include "platform/PlatformSurface.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <vector>

struct SDL_Window;
struct SDL_Cursor;
struct SDL_Renderer;
struct SDL_Texture;
union SDL_Event;

namespace mocca::backends
{
	class SDL3PlatformInterface;

	class SDL3PlatformSurface : public mocca::PlatformSurface
	{
	public:
		SDL3PlatformSurface(
			SDL3PlatformInterface& owner,
			const mocca::SurfaceDesc& desc,
			bool software = false
		);
		~SDL3PlatformSurface() override;

		void CollectEvents(mocca::InputBatch& batch) override;
		auto ShouldClose() -> bool override;

		void HandleEvent(const SDL_Event& event);
		void PushClose();

		void BeginFrame() override;
		void EndFrame() override;
		auto Size() -> mocca::IVec2 override;
		auto FramebufferSize() -> mocca::IVec2 override;
		auto Scale() -> mocca::Vector2 override;

		auto GfxHandle() -> mocca::gfx::GraphicsHandle override;

		auto PresentRaster(
			std::span<const std::byte> rgba,
			int width,
			int height,
			int stride
		) -> bool override;

		void SetCursor(mocca::CursorShapeType shape) override;
		void SetImeCursorRect(mocca::Rectangle rect) override;
		void SetTextInputEnabled(bool enabled) override;
		auto PrimaryModifier() -> mocca::PrimaryModifier override;

		auto CreateA11yBridge(mocca::Surface& owner)
			-> std::unique_ptr<mocca::aria::Bridge> override;
		auto A11yRootBounds()
			-> std::optional<mocca::aria::RootBounds> override;

	private:
		static auto ToKeyCode(int scancode) -> mocca::KeyCode;
		static auto ToModifiers(std::uint32_t mods) -> mocca::Modifiers;
		auto _cursorFor(mocca::CursorShapeType shape) -> SDL_Cursor*;

		static constexpr std::size_t CursorCount =
			static_cast<std::size_t>(mocca::CursorShapeType::AllResize) + 1;

		SDL3PlatformInterface& _owner;
		SDL_Window* _window = nullptr;
		void* _glContext = nullptr;
		SDL_Renderer* _renderer = nullptr;
		SDL_Texture* _rasterTexture = nullptr;
		int _rasterWidth = 0;
		int _rasterHeight = 0;
		bool _software = false;
		std::uint32_t _windowId = 0;
		bool _shouldClose = false;
		std::vector<std::uint64_t> _activeFingers;
		std::uint64_t _primaryFinger = 0;
		float _lastMouseX = 0.0F;
		float _lastMouseY = 0.0F;

		std::array<SDL_Cursor*, CursorCount> _cursors{};
		mocca::CursorShapeType _cursor = mocca::CursorShapeType::Default;

		mocca::InputBatch _pending;
	};
}
