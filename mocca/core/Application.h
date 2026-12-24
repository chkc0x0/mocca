#pragma once
#include "Context.h"
#include "Surface.h"
#include "style/StyleSheet.h"
#include "core/FramePipeline.h"
#include "core/Logger.h"
#include "core/Timer.h"
#include "core/async/ThreadPool.h"
#include "utils/ThreadGuard.h"
#include "gfx/RenderDevice.h"
#include "gfx/TextureRegistry.h"
#include "platform/PlatformInterface.h"
#include "text/FontRegistry.h"
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <string>

namespace mocca
{
	namespace detail
	{
		struct TypeInterners;
	}

	enum class ApplicationEvent : uint64_t
	{
		// app.init (data = nullptr)
		// called in the first tick
		Init = 0x563f6467da5e005a,

		// app.shutdown (data = nullptr)
		// called at destructor
		Shutdown = 0x88bab3ab1b23a982,

		// app.poll (data = nullptr) / obsolete but too lazy to remove
		// emitted every tick before input collection
		Poll = 0x2dc706262aa3f105,

		// surface.created (data = Surface*) / cancellable / obsolete
		// called before adding surface to surface list
		SurfaceCreated = 0x1ef43f299f709040,

		// surface.closed (data = Surface*) / cancellable
		// called on RequestClose()
		SurfaceClosed = 0xe932d1695758b080,

		// surface.destroyed (data = Surface*)
		// called on ~Surface
		SurfaceDestroyed = 0xf9580567ec3be68b,
	};

	class mc_api Application
	{
	public:
		static Application* main;

		Application(const std::string& appId);
		~Application();

		void Tick(double dt);
		void Tick();
		void Render();
		void DumpTree();

		static auto GetAppID() -> const ApplicationID&;
		static void SetDefaultLogCallback();

		auto RegisterSurface(const SurfaceDesc& desc) -> Surface*;

		// return false in order to stop callback invocations
		// and/or reject an event (e.g: surface.closed)
		void On(
			ApplicationEvent event,
			std::function<bool(void*, void*)> cb,
			void* userData = nullptr
		);

		void On(
			std::string_view event,
			std::function<bool(void*, void*)> cb,
			void* userData = nullptr
		);

		auto EmitEvent(ApplicationEvent, void* data = nullptr) -> bool;
		auto EmitEvent(std::string_view event, void* data = nullptr) -> bool;
		void RemoveCallbacks(std::string_view event);

		void Print() const;
		auto IsRunning() const -> bool
		{
			return !_surfaces.empty();
		}

		[[nodiscard]] static auto IsMainThread() -> bool
		{
			return detail::ThreadGuard::IsUiThread();
		}

		auto GetInterners() const -> detail::TypeInterners*
		{
			return _interners.get();
		}

		auto Fonts() -> mtext::FontRegistry&
		{
			return _fonts;
		}

		auto Textures() -> gfx::TextureRegistry&
		{
			return _textures;
		}

		auto StyleSheets() -> styles::StyleSheetList&
		{
			return _sheets;
		}

		[[nodiscard]] auto StyleSheets() const -> const styles::StyleSheetList&
		{
			return _sheets;
		}

		auto Concurrency() -> async::ThreadPool&
		{
			return *_pool;
		}

		auto Timers() -> TimerQueue&
		{
			return *_timers;
		}

		[[nodiscard]] auto NextWakeDelayMs() const -> double;

		auto Pipeline() -> FramePipeline&
		{
			return *_pipeline;
		}

		void FlushRender();

		void SetWorkerPoolOptions(const async::PoolOptions& options);

		void SetReducedMotion(bool on)
		{
			_reducedMotion = on;
		}

		[[nodiscard]] auto ReducedMotion() const -> bool
		{
			return _reducedMotion;
		}

		void SetTimeScale(float scale)
		{
			_timeScale = scale < 0.0F ? 0.0F : scale;
		}

		[[nodiscard]] auto TimeScale() const -> float
		{
			return _timeScale;
		}

		static void PostToMain(std::function<void()> fn)
		{
			async::postToMain(std::move(fn));
		}

		auto GetRenderDevice() -> gfx::RenderDevice*
		{
			return _gfxDevice.get();
		}

		auto Platform() -> platform::PlatformInterface*
		{
			return _platform.get();
		}

		void SetRenderDevice(std::unique_ptr<gfx::RenderDevice> device);

		void SetPlatformInterface(
			std::unique_ptr<platform::PlatformInterface> plat
		);

		void InvalidateText();

	private:
		void _createPendingSurfaces();
		void _reparentPendingSurfaces();

		void _drainMailbox();
		void _fireTimers();

		auto _buildFramePacket(Surface& surface) -> gfx::FramePacket;
		auto _ownerOfComponent(detail::NodeId id) -> Surface*;
		void _consumeFrame(gfx::FramePacket& packet);
		void _applyRenderThreading();

		ApplicationID _id;

		struct
		{
			LogCallback Callback{nullptr};
			void* LogUserData{nullptr};
			ErrorCode LastError{ErrorCode::None};
		} _logger;

		styles::StyleSheetList _sheets;

		std::vector<std::unique_ptr<Surface>> _surfaces;
		std::vector<Surface*> _platformSurfaces;
		std::vector<std::pair<Surface*, std::unique_ptr<Surface>>>
			_pendingSurfaces;
		std::vector<std::tuple<Surface*, Surface*, Surface*>> _pendingReparents;

		bool _inTick = false;
		bool _init = false;
		std::uint64_t _componentGeneration = 0;
		bool _stateOnEffectWarned = false;
		bool _reducedMotion = false;
		float _timeScale = 1.0F;
		bool _hasLast = false;
		uint32_t _stateOnEffectStreak = 0;
		uint32_t _a11yPruneCounter = 0;

		std::chrono::steady_clock::time_point _last;
		std::size_t _animationsActive = 0;

		std::unique_ptr<detail::TypeInterners> _interners;
		mtext::FontRegistry _fonts;
		gfx::TextureRegistry _textures;
		std::vector<const gfx::Texture*> _textureScratch;
		std::unique_ptr<gfx::RenderDevice> _gfxDevice;
		std::unique_ptr<platform::PlatformInterface> _platform;
		std::unique_ptr<async::ThreadPool> _pool;
		std::unique_ptr<TimerQueue> _timers;
		std::unique_ptr<FramePipeline> _pipeline;

		struct
		{
			struct EventCallback
			{
			public:
				// void(void* data, void* user)
				std::function<bool(void*, void*)> Callback;
				void* User;
			};

			std::unordered_map<uint64_t, std::vector<EventCallback>> Events;

			struct PendingEventOp
			{
				uint64_t Hash;
				bool Clear;
				EventCallback Cb;
			};

			std::vector<PendingEventOp> PendingEvents;
			int EmitDepth = 0;
		} _events;

		void _drainPendingEvents();

		Context _context;

		friend class Surface;
		friend auto useContext() -> Context*;
	};
}
