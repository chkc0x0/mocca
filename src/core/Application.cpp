#include "core/Application.h"
#include "core/HookStore.h"
#include "widgets/ComponentRegistry.h"
#include "core/Node.h"
#include "core/Logger.h"
#include "gfx/ImageDecoderRegistry.h"
#include "gfx/RenderTarget.h"
#include "text/TextPreflight.h"
#include "utils/Metrics.h"
#include "utils/ScopedProfiler.h"
#include "utils/StartupTrace.h"
#include "utils/TypeInterners.h"
#include <algorithm>
#include <cmath>
#include <optional>
#include <cstdlib>
#include <string_view>
#include <utility>
#include <vector>

namespace
{
	struct EventEmitScope
	{
		int& Depth;

		explicit EventEmitScope(int& depth) : Depth{depth}
		{
			++Depth;
		}

		~EventEmitScope()
		{
			--Depth;
		}
	};

	struct StartupProbe
	{
		bool Active = false;
		bool Ticked = false;
		bool Rendered = false;
		bool Presented = false;
		mocca::detail::Metrics::Snapshot Before{};

		static auto Get() -> StartupProbe&
		{
			static StartupProbe probe;
			return probe;
		}
	};

	inline auto SpanIf(bool on, std::string_view name)
		-> mocca::detail::StartupTrace::Span
	{
		if (!on)
		{
			return {};
		}
		return mocca::detail::StartupTrace::Span{name};
	}
}

namespace mocca
{
	Application* Application::main{nullptr};

	Application::Application(const std::string& appId)
	{
		auto ctorSpan = SpanIf(detail::StartupTrace::Enabled(), "app.ctor");
		auto& startup = StartupProbe::Get();
		startup.Active = detail::StartupTrace::Enabled();
		startup.Before = detail::Metrics::Now();

		mc_assert(
			main == nullptr,
			"an application instance must not already exist"
		);
		_id = ApplicationID(appId);
		main = this;
		detail::ThreadGuard::Bind();

		_context._store->SetMarkDirty(
			[this](detail::NodeId id) -> void
			{
				mc_assertUiThread("setState");
				_context._store->InsertDirty(id);

				Surface* owner = _ownerOfComponent(id);

				if (owner != nullptr)
				{
					owner->MarkComponentDirty(id);
					if (!owner->IsPlatformBacked() &&
						owner->GetParent() != nullptr)
					{
						owner->GetParent()->MarkDirty();
					}
				}
			}
		);

		auto envFlag = [](const char* name) -> bool
		{
			const char* value = getenv(name);
			if (value == nullptr)
			{
				return false;
			}
			return value[0] == '1' || value[0] == 't' || value[0] == 'T' ||
				   value[0] == 'y' || value[0] == 'Y' || value[0] == 'o' ||
				   value[0] == 'O';
		};
		_reducedMotion = envFlag("MOCCA_REDUCED_MOTION") ||
						 envFlag("MC_REDUCED_MOTION");

		auto envScale = [](const char* name) -> std::optional<float>
		{
			const char* value = getenv(name);
			if (value == nullptr || value[0] == '\0')
			{
				return std::nullopt;
			}
			char* end = nullptr;
			float scale = strtof(value, &end);
			if (end == value || !std::isfinite(scale))
			{
				return std::nullopt;
			}
			return std::max(0.0F, scale);
		};
		if (auto scale = envScale("MOCCA_TIME_SCALE"))
		{
			_timeScale = *scale;
		}
		else if (auto scale = envScale("MC_TIME_SCALE"))
		{
			_timeScale = *scale;
		}

		_interners = std::make_unique<detail::TypeInterners>();
		_timers = std::make_unique<TimerQueue>();
		if (auto* tcount = getenv("MC_THREADS"))
		{
			char* endptr;
			_pool = std::make_unique<async::ThreadPool>(
				strtoul(tcount, &endptr, 10)
			);
		}
		else
		{
			_pool = std::make_unique<async::ThreadPool>();
		}
		_pipeline = std::make_unique<FramePipeline>(
			[this](gfx::FramePacket& packet) -> void { _consumeFrame(packet); }
		);
		async::detail::setWakeHandler(
			[this]() -> void
			{
				if (_platform != nullptr)
				{
					_platform->Wake();
				}
			}
		);
		gfx::ImageDecoderRegistry::EnsureBuiltins();

		_fonts.SetInvalidateHook([this]() -> void { InvalidateText(); });
	}

	void Application::InvalidateText()
	{
		mc_assertUiThread("Application::InvalidateText");

		std::vector<Surface*> stack;
		stack.reserve(_surfaces.size());

		for (auto& surface : _surfaces)
		{
			stack.push_back(surface.get());
		}

		while (!stack.empty())
		{
			auto* surface = stack.back();
			stack.pop_back();

			surface->MarkDirty();
			surface->MarkRootComponentDirty();
			surface->RequestRepaint();

			for (auto& child : surface->_children)
			{
				stack.push_back(child.get());
			}
		}
	}

	Application::~Application()
	{
		detail::StartupTrace::Report("app_destroyed");

		if (_timers != nullptr)
		{
			_timers->ClearAll();
		}

		_init = false;

		_pipeline->Flush();

		async::detail::setWakeHandler({});
		_pool.reset();

		EmitEvent(ApplicationEvent::Shutdown, nullptr);

		for (auto& s : _surfaces)
		{
			Surface::AnnounceSubtreeDestroyed(s.get());
			s.reset();
		}

		_gfxDevice.reset();

		if (main == this)
		{
			main = nullptr;
			detail::ThreadGuard::Unbind();
		}
	}

	void Application::SetWorkerPoolOptions(const async::PoolOptions& options)
	{
		mc_assertUiThread("Application::SetWorkerPoolOptions");
		_pool = std::make_unique<async::ThreadPool>(options);
	}

	auto Application::_ownerOfComponent(detail::NodeId id) -> Surface*
	{
		if (detail::Node* node = _context.FindNodeById(id))
		{
			return node->Surface;
		}

		for (auto& surface : _surfaces)
		{
			if (surface != nullptr)
			{
				if (auto* found = surface->_findSurfaceWithRootComponent(id))
				{
					return found;
				}
			}
		}

		return _context._currentSurface;
	}

	void Application::_drainMailbox()
	{
		mc_assertUiThread("Application::_drainMailbox");

		async::drainMainThread();
		_fireTimers();
		async::drainMainThread();
	}

	void Application::_fireTimers()
	{
		mc_assertUiThread("Application::_fireTimers");
		if (_timers != nullptr)
		{
			_timers->FireDue(_context._timeMs, TimerQueue::MaxPerDrain);
		}
	}

	auto Application::NextWakeDelayMs() const -> double
	{
		if (_context._store->ActiveAnimationCount() > 0 ||
			_context._store->DirtyCount() > 0)
		{
			return 0.0;
		}

		for (const auto& surface : _surfaces)
		{
			if (surface->IsAnimating())
			{
				return 0.0;
			}
		}

		if (_timers == nullptr)
		{
			return -1;
		}

		return _timers->NextDelayMs(_context._timeMs);
	}

	void Application::Tick()
	{
		auto now = std::chrono::steady_clock::now();
		double dt = 0.0;
		if (_hasLast)
		{
			dt = std::chrono::duration<double>(now - _last).count();
			dt = std::min(dt, 0.1);
		}
		_last = now;
		_hasLast = true;
		Tick(dt);
	}

	void Application::Tick(double dt)
	{
		mc_assertUiThread("Application::Tick");
		mc_profileFunction();
		mc_profileFrame();
		mocca::detail::plotMemory();

		detail::ProfilerPlot::Reset();

		auto& probe = StartupProbe::Get();
		bool firstTick = probe.Active && !probe.Ticked;
		if (firstTick)
		{
			probe.Ticked = true;
		}
		auto tickSpan = SpanIf(firstTick, "first.tick");

		if (!_init)
		{
			_init = true;
			auto initSpan = SpanIf(firstTick, "first.tick.init-event");
			EmitEvent(ApplicationEvent::Init, nullptr);
		}

		if (_gfxDevice != nullptr)
		{
			auto gfxSpan = SpanIf(firstTick, "first.tick.gfx-init");
			if (!_gfxDevice->Initialize())
			{
				mc_error(
					ErrorCode::InvalidState,
					"RenderDevice failed to initialize! is this UB?"
				);
			}
		}

		_inTick = true;
		double animationDt = dt * static_cast<double>(_timeScale);
		_context._timeMs += dt * 1000.0;

		std::erase_if(
			_surfaces,
			[](const auto& s) -> auto
			{
				if (s->GetState() == SurfaceState::Dead)
				{
					Surface::AnnounceSubtreeDestroyed(s.get());
					return true;
				}

				return false;
			}
		);

		EmitEvent(ApplicationEvent::Poll, nullptr);
		if (_platform)
		{
			auto pumpSpan = SpanIf(firstTick, "first.tick.pump-events");
			_platform->PumpEvents();
		}

		{
			auto mailboxSpan = SpanIf(firstTick, "first.tick.mailbox");
			_drainMailbox();
		}

		_animationsActive = _context._store->FlushAnimations(animationDt);

		if (auto generation = widgets::ComponentRegistry::Generation();
			generation != _componentGeneration)
		{
			_componentGeneration = generation;

			std::vector<Surface*> stack;
			stack.reserve(_surfaces.size());
			for (auto& surface : _surfaces)
			{
				stack.push_back(surface.get());
			}

			while (!stack.empty())
			{
				auto* surface = stack.back();
				stack.pop_back();

				surface->MarkDirty();
				surface->MarkRootComponentDirty();
				surface->RequestRepaint();

				for (auto& child : surface->_children)
				{
					stack.push_back(child.get());
				}
			}
		}

		{
			auto surfaceSpan = SpanIf(firstTick, "first.tick.surfaces");
			for (auto& surface : _surfaces)
			{
				surface->Tick(animationDt);
			}
		}

		_inTick = false;

		{
			auto effectSpan = SpanIf(firstTick, "first.tick.effects");
			_context._store->FlushLayoutEffects(nullptr);
			_context._store->FlushEffects();
		}

		bool hadInput = _context.HadInputThisFrame();
		_context.ClearFrameInput();

		if (_context._store->DirtyFromEffect() && !hadInput &&
			_animationsActive == 0)
		{
			if (++_stateOnEffectStreak > 16 && !_stateOnEffectWarned)
			{
				_stateOnEffectWarned = true;

				auto id = _context._store->LastDirty();
				std::string_view kind = "unknown";
				if (auto* node = _context.FindNodeById(id);
					node != nullptr && node->IsComponent())
				{
					kind = node->NodeKind();
				}

				mc_error(
					ErrorCode::InvalidState,
					"effects have set state on {} frames with no "
					"input. an effect is probably setting state "
					"unconditionally ({}, component #{})",
					_stateOnEffectStreak,
					kind,
					id
				);
			}
		}
		else
		{
			_stateOnEffectStreak = 0;
			_stateOnEffectWarned = false;
		}

		_context._store->ClearDirty();

		if (++_a11yPruneCounter >= 120)
		{
			_a11yPruneCounter = 0;
			_interners->A11y.Prune();
		}

		{
			auto createSpan = SpanIf(firstTick, "first.tick.create-surfaces");
			_createPendingSurfaces();
			_reparentPendingSurfaces();
		}
	}

	void Application::Render()
	{
		mc_assertUiThread("Application::Render");
		mc_profileFunction();

		auto& probe = StartupProbe::Get();
		bool firstRender = probe.Active && !probe.Rendered;
		if (firstRender)
		{
			probe.Rendered = true;
		}

		{
			auto paintSpan = SpanIf(firstRender, "first.render.paint");
			for (auto& surf : _surfaces)
			{
				surf->Paint();
			}
		}

		for (auto& surface : _platformSurfaces)
		{
			if (surface->_target == nullptr)
			{
				continue;
			}

			auto packetSpan = SpanIf(firstRender, "first.render.packet");
			_pipeline->Submit(_buildFramePacket(*surface));
		}

		{
			auto releaseSpan = SpanIf(firstRender, "first.render.releases");
			_textures.FlushReleases();
		}
	}

	auto Application::_buildFramePacket(Surface& surface) -> gfx::FramePacket
	{
		auto* plat = surface.GetPlatform();
		auto size = plat->Size();

		surface.SyncTextureConsumers(_textures);
		_textureScratch.clear();
		_textures.CollectFor(&surface, _textureScratch);

		return {
			*surface._target,
			surface.GetDrawData(),
			_textureScratch,
			{
				.X = static_cast<float>(size.X),
				.Y = static_cast<float>(size.Y),
			},
			plat->Scale(),
		};
	}

	void Application::_consumeFrame(gfx::FramePacket& packet)
	{
		mc_profileScope("Surface::Render");

		auto& target = *packet.Target;
		auto* plat = &target.GetPlatform();

		auto& probe = StartupProbe::Get();
		bool firstPresent = probe.Active && !probe.Presented;
		auto commands = packet.Commands.size();

		{
			auto presentSpan = SpanIf(firstPresent, "first.present");

			{
				auto beginSpan =
					SpanIf(firstPresent, "first.present.begin-frame");
				plat->BeginFrame();
			}

			if (_gfxDevice != nullptr)
			{
				auto drawSpan = SpanIf(firstPresent, "first.present.draw");
				if (auto* renderer = target.EnsureRenderer(*_gfxDevice))
				{
					gfx::detail::reportMissingFeatures(
						packet.Commands,
						renderer->Capabilities(),
						target.ReportedFeatures
					);

					renderer->Render(packet);
				}
			}

			{
				mc_profileScope("EndFrame");
				auto endSpan = SpanIf(firstPresent, "first.present.end-frame");
				plat->EndFrame();
			}
		}

		if (!firstPresent)
		{
			return;
		}

		probe.Presented = true;

		detail::StartupTrace::Mark("first.pixel");
		detail::StartupTrace::Metric(
			"ttfp_commands",
			static_cast<double>(commands)
		);
		detail::StartupTrace::Metric(
			"ttfp_pending_surfaces",
			static_cast<double>(_platformSurfaces.size())
		);

		if (probe.Active)
		{
			auto delta = detail::Metrics::Delta(probe.Before);
			detail::StartupTrace::Metric(
				"ttfp_text_shape_ms",
				detail::Metrics::Millis(
					delta[detail::Metrics::Stage::TextShape]
				)
			);
			detail::StartupTrace::Metric(
				"ttfp_text_shape_calls",
				static_cast<double>(
					delta[detail::Metrics::Stage::TextShape].Calls
				)
			);
			detail::StartupTrace::Metric(
				"ttfp_text_layout_ms",
				detail::Metrics::Millis(
					delta[detail::Metrics::Stage::TextLayout]
				)
			);
			detail::StartupTrace::Metric(
				"ttfp_font_load_ms",
				detail::Metrics::Millis(delta[detail::Metrics::Stage::FontLoad])
			);
			detail::StartupTrace::Metric(
				"ttfp_image_decode_ms",
				detail::Metrics::Millis(
					delta[detail::Metrics::Stage::ImageDecode]
				)
			);

			auto preflight = mtext::detail::TextPreflight::Stats();
			detail::StartupTrace::Metric(
				"ttfp_preflight_blocked_ms",
				static_cast<double>(preflight.BlockedNanos) / 1.0e6
			);
			detail::StartupTrace::Metric(
				"ttfp_preflight_blocked_frames",
				static_cast<double>(preflight.BlockedFrames)
			);
			detail::StartupTrace::Metric(
				"ttfp_preflight_timeouts",
				static_cast<double>(preflight.Timeouts)
			);
		}

		detail::StartupTrace::Report("first_present");
	}

	void Application::_applyRenderThreading()
	{
		auto features = _gfxDevice != nullptr
							? _gfxDevice->Capabilities().Features
							: 0;

		if ((features & gfx::bits(gfx::Feature::RenderThread)) != 0)
		{
			mc_warning(
				"render device wants a render thread of its own; frames are "
				"consumed inline until one exists"
			);
		}

		_pipeline->SetInline(true);
	}

	void Application::FlushRender()
	{
		mc_assertUiThread("Application::FlushRender");
		_pipeline->Flush();
	}

	void Application::_createPendingSurfaces()
	{
		std::erase_if(
			_pendingSurfaces,
			[this](std::pair<Surface*, std::unique_ptr<Surface>>& pair) -> auto
			{
				if (pair.second->IsPlatformBacked())
				{
					_platformSurfaces.push_back(pair.second.get());
				}

				if (pair.first != nullptr &&
					pair.first->GetState() == SurfaceState::Alive)
				{
					pair.first->_children.push_back(std::move(pair.second));
					pair.first->MarkDirty();
				}
				else
				{
					_surfaces.push_back(std::move(pair.second));
				}
				return true;
			}
		);
	}

	void Application::_reparentPendingSurfaces()
	{
		for (auto& [origin, child, target] : _pendingReparents)
		{
			if (child->GetState() != SurfaceState::Alive ||
				child->_desc.Parent != origin)
			{
				continue;
			}

			auto owned = child->_desc.Parent->DetachChild(child);
			if (owned == nullptr)
			{
				continue;
			}

			if (target != nullptr)
			{
				child->_desc.Parent = target;
				target->_children.push_back(std::move(owned));
			}
			else
			{
				child->_desc.Parent = nullptr;
				_surfaces.push_back(std::move(owned));
			}
			((target != nullptr) ? target : child)->MarkDirty();
		}
		_pendingReparents.clear();
	}

	void Application::On(
		std::string_view event,
		std::function<bool(void*, void*)> cb,
		void* userData
	)
	{
		auto hash = detail::hashString(event);
		if (_events.EmitDepth > 0)
		{
			_events.PendingEvents.push_back({
				.Hash = hash,
				.Clear = false,
				.Cb = {.Callback = std::move(cb), .User = userData},
			});
			return;
		}

		_events.Events[hash].push_back(
			{.Callback = std::move(cb), .User = userData}
		);
	}

	void Application::On(
		ApplicationEvent event,
		std::function<bool(void*, void*)> cb,
		void* userData
	)
	{
		auto hash = static_cast<uint64_t>(event);
		if (_events.EmitDepth > 0)
		{
			_events.PendingEvents.push_back({
				.Hash = hash,
				.Clear = false,
				.Cb = {
					.Callback = std::move(cb),
					.User = userData,
				},
			});
			return;
		}

		_events.Events[hash].push_back(
			{.Callback = std::move(cb), .User = userData}
		);
	}

	auto Application::EmitEvent(std::string_view event, void* data) -> bool
	{
		auto it = _events.Events.find(detail::hashString(event));
		if (it == _events.Events.end())
		{
			return true;
		}

		bool result = true;

		{
			EventEmitScope scope{_events.EmitDepth};

			result = std::ranges::all_of(
				it->second,
				[data](const auto& cb) -> auto
				{ return cb.Callback(data, cb.User); }
			);
		}

		_drainPendingEvents();
		return result;
	}

	auto Application::EmitEvent(ApplicationEvent event, void* data) -> bool
	{
		auto it = _events.Events.find(static_cast<uint64_t>(event));
		if (it == _events.Events.end())
		{
			return true;
		}

		bool result = true;

		{
			EventEmitScope scope{_events.EmitDepth};

			result = std::ranges::all_of(
				it->second,
				[data](const auto& cb) -> auto
				{ return cb.Callback(data, cb.User); }
			);
		}

		_drainPendingEvents();
		return result;
	}

	void Application::RemoveCallbacks(std::string_view event)
	{
		auto hash = detail::hashString(event);
		if (_events.EmitDepth > 0)
		{
			_events.PendingEvents.push_back(
				{.Hash = hash, .Clear = true, .Cb = {}}
			);
			return;
		}

		auto it = _events.Events.find(hash);
		if (it != _events.Events.end())
		{
			it->second.clear();
		}
	}

	void Application::_drainPendingEvents()
	{
		if (_events.EmitDepth > 0 || _events.PendingEvents.empty())
		{
			return;
		}

		for (auto& op : _events.PendingEvents)
		{
			if (op.Clear)
			{
				_events.Events[op.Hash].clear();
			}
			else
			{
				_events.Events[op.Hash].push_back(std::move(op.Cb));
			}
		}

		_events.PendingEvents.clear();
	}

	auto Application::RegisterSurface(const SurfaceDesc& desc) -> Surface*
	{
		auto registerSpan =
			SpanIf(detail::StartupTrace::Enabled(), "app.register-surface");

		auto surface = std::make_unique<Surface>(desc);
		auto* ptr = surface.get();

		if (((desc.Flags & SurfaceFlags::External) != 0U))
		{
			if (_platform && _gfxDevice)
			{
				surface->_platform =
					_platform->CreateSurface(desc, _gfxDevice->Requirements());
			}
			else
			{
				mc_error(
					ErrorCode::InvalidState,
					"tried to create an external surface but either "
					"RenderDevice "
					"or PlatformInterface was not set. window WONT be created"
				);
			}
		}

		if (surface->_platform != nullptr)
		{
			surface->_target = std::make_unique<gfx::RenderTarget>(
				*ptr,
				*surface->_platform,
				_textures
			);
			surface->_a11y = surface->_platform->CreateA11yBridge(*surface);
		}

		if (!EmitEvent(ApplicationEvent::SurfaceCreated, ptr))
		{
			return nullptr;
		}

		ptr->_desc.Parent = desc.Parent;

		if (!_inTick)
		{
			if (ptr->IsPlatformBacked())
			{
				_platformSurfaces.push_back(ptr);
			}

			if (desc.Parent != nullptr)
			{
				desc.Parent->_children.push_back(std::move(surface));
				desc.Parent->MarkDirty();
			}
			else
			{
				_surfaces.push_back(std::move(surface));
			}
		}
		else
		{
			_pendingSurfaces.emplace_back(desc.Parent, std::move(surface));
		}
		return ptr;
	}

	ApplicationID::ApplicationID(const std::string& id)
	{
		mc_assert(ValidateID(id), "invalid application id {}", id);

		_id = id;

		_firstDot = _id.find('.');
		_lastDot = _id.rfind('.');
	}

	auto ApplicationID::GetCompoundID() const -> std::string
	{
		return std::string(Domain()) + "." + std::string(Organization()) + "." +
			   std::string(Name());
	}

	auto ApplicationID::Domain() const -> std::string_view
	{
		if (_firstDot == _lastDot)
		{
			return "com";
		}

		return std::string_view(_id).substr(0, _firstDot);
	}

	auto ApplicationID::Name() const -> std::string_view
	{
		return std::string_view(_id).substr(_lastDot + 1);
	}

	auto ApplicationID::Organization() const -> std::string_view
	{
		if (_firstDot == _lastDot)
		{
			return std::string_view(_id).substr(0, _firstDot);
		}

		return std::string_view(_id).substr(
			_firstDot + 1,
			_lastDot - _firstDot - 1
		);
	}

	void Application::Print() const
	{
		mc_profileFunction();
		mc_info("[Application id={}]", GetAppID().GetCompoundID());

		for (const auto& surface : _surfaces)
		{
			surface->Print(1);
		}
	}

	auto useContext() -> Context*
	{
		mc_assert(
			Application::main != nullptr,
			"expected to have an application instance running"
		);
		return &Application::main->_context;
	}

	auto Application::GetAppID() -> const ApplicationID&
	{
		mc_assert(
			main != nullptr,
			"expected to have an Application instance running"
		);

		return main->_id;
	}

	void Application::SetPlatformInterface(
		std::unique_ptr<platform::PlatformInterface> plat
	)
	{
		if (plat == nullptr)
		{
			mc_error(ErrorCode::InvalidArgument, "platform is...null?");
			return;
		}

		_platform = std::move(plat);
		detail::StartupTrace::Mark("app.set-platform");
	}

	void Application::SetRenderDevice(std::unique_ptr<gfx::RenderDevice> device)
	{
		if (device == nullptr)
		{
			mc_error(ErrorCode::InvalidArgument, "gfx device is...null?");
			return;
		}

		_gfxDevice = std::move(device);
		_applyRenderThreading();
		detail::StartupTrace::Mark("app.set-device");
	}
}
