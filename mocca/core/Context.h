#pragma once
#include "ContextKey.h"
#include "HookFrame.h"
#include "Identifiers.h"
#include "core/Logger.h"
#include <concepts>
#include <cstdint>
#include <memory>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace mocca
{
	class Application;
	class Surface;
	struct SurfaceDesc;

	namespace detail
	{
		class HookStore;
		class ComponentScope;
		class ContextReconcileScope;
		struct Node;
	}

	struct Context
	{
	public:
		class RenderScope;

		Context();
		~Context();

		Context(const Context&) = delete;
		auto operator=(const Context&) -> Context& = delete;

		auto CreateSurface(const SurfaceDesc& desc) -> Surface*;
		auto FindNodeById(detail::NodeId id) -> detail::Node*;

		template <class T> void Provide(const ContextKey<T>& key, T value)
		{
			mc_assert(
				detail::hasCurrentFrame(),
				"Context::Provide can only be called during component render"
			);
			if (!detail::hasCurrentFrame())
			{
				return;
			}

			auto ptr = std::make_shared<const T>(std::move(value));
			_provide(
				key.Id(),
				detail::contextTypeToken<T>(),
				std::static_pointer_cast<const void>(ptr),
				&Equals<T>
			);
		}

		template <class T>
		void Provide(std::string_view key, T value, T fallback)
		{
			Provide<T>({key, fallback}, value);
		}

		template <class T> void Provide(std::string_view key, T value)
		{
			Provide<T>({key, {}}, value);
		}

		template <class T> auto Get(const ContextKey<T>& key) -> const T&
		{
			mc_assert(
				detail::hasCurrentFrame(),
				"Context::Get can only be called during component render"
			);
			if (!detail::hasCurrentFrame())
			{
				return key.Fallback();
			}

			return Read<T>(_resolveProvider(key.Id()), key);
		}

		template <class T>
		auto Read(detail::NodeId provider, const ContextKey<T>& key) -> const T&
		{
			if (provider == 0)
			{
				return key.Fallback();
			}

			auto pit = _providers.find(provider);
			if (pit == _providers.end())
			{
				return key.Fallback();
			}

			auto vit = pit->second.find(key.Id());
			if (vit == pit->second.end() ||
				vit->second.TypeToken != detail::contextTypeToken<T>())
			{
				return key.Fallback();
			}

			return *static_cast<const T*>(vit->second.Value.get());
		}

		template <class T> auto Peek(const ContextKey<T>& key) -> const T&
		{
			if (!detail::hasCurrentFrame())
			{
				return key.Fallback();
			}

			return Read<T>(_resolveProvider(key.Id(), false), key);
		}

		template <class T> auto Peek(std::string_view key) -> const T&
		{
			return Peek<T>({key, {}});
		}

		template <class T> auto Get(std::string_view key, T fallback) -> T
		{
			return Get<T>({key, fallback});
		}

		template <class T> auto Get(std::string_view key) -> T
		{
			return Get<T>({key, {}});
		}

		void NotifyPrimitive(detail::NodeId provider);

		[[nodiscard]] auto TimeMs() const -> double
		{
			return _timeMs;
		}

		[[nodiscard]] auto CurrentSurface() const -> Surface*
		{
			return _currentSurface;
		}

		void RequestRepaint();

	protected:
		void NoteInput()
		{
			_inputThisFrame = true;
		}

		[[nodiscard]] auto HadInputThisFrame() const -> bool
		{
			return _inputThisFrame;
		}

		void ClearFrameInput()
		{
			_inputThisFrame = false;
		}

	private:
		struct ContextValue
		{
			std::shared_ptr<const void> Value;
			const void* TypeToken = nullptr;
			bool (*Equals)(const void*, const void*) = nullptr;
		};

		struct ConsumerRecord
		{
			detail::NodeId Component = 0;
			detail::NodeId Provider = 0;
			class Surface* Surface = nullptr;
		};

		struct RenderState
		{
			detail::NodeId Component = 0;
			class Surface* Surface = nullptr;
			std::unordered_set<std::uint64_t> Provided;
			std::unordered_set<std::uint64_t> Consumed;
		};

		std::unique_ptr<detail::HookStore> _store;
		std::unordered_map<detail::NodeId, detail::Node*> _nodes;
		Surface* _currentSurface{nullptr};
		double _timeMs{0.0};
		bool _inputThisFrame = false;

		std::unordered_map<
			detail::NodeId,
			std::unordered_map<std::uint64_t, ContextValue>>
			_providers;
		std::unordered_map<
			detail::NodeId,
			std::unordered_map<std::uint64_t, ConsumerRecord>>
			_consumers;
		std::vector<RenderState> _renders;
		std::vector<detail::NodeId> _reconcileAncestors;

		[[nodiscard]] auto _beginComponent(detail::NodeId id) -> RenderScope;

		void _provide(
			std::uint64_t keyId,
			const void* typeToken,
			std::shared_ptr<const void> value,
			bool (*equals)(const void*, const void*)
		);
		auto _resolveProvider(std::uint64_t keyId, bool consume = true)
			-> detail::NodeId;

		[[nodiscard]] auto _providerAt(
			detail::NodeId id,
			std::uint64_t keyId,
			std::unordered_set<detail::NodeId>& seen
		) const -> bool;
		[[nodiscard]] auto _providerInNodeChain(
			detail::Node* node,
			std::uint64_t keyId,
			std::unordered_set<detail::NodeId>& seen
		) const -> detail::NodeId;
		[[nodiscard]] auto _providerInAncestors(
			std::uint64_t keyId,
			std::unordered_set<detail::NodeId>& seen
		) const -> detail::NodeId;
		[[nodiscard]] auto _providerInRenders(
			std::uint64_t keyId,
			std::unordered_set<detail::NodeId>& seen
		) const -> detail::NodeId;
		[[nodiscard]] auto _providerAcrossSurfaces(
			Surface* surface,
			std::uint64_t keyId,
			std::unordered_set<detail::NodeId>& seen
		) -> detail::NodeId;
		void _endRender(detail::NodeId component);
		void _removeComponents(const std::unordered_set<detail::NodeId>& ids);
		void _invalidateConsumersOfKey(std::uint64_t keyId);
		void _invalidateConsumersOfProvider(
			detail::NodeId provider,
			std::uint64_t keyId
		);
		static void MarkConsumer(const ConsumerRecord& record);

		template <class T>
		static auto Equals(const void* a, const void* b) -> bool
		{
			if (a == nullptr || b == nullptr)
			{
				return a == b;
			}

			if constexpr (requires(const T& x, const T& y) {
							  { x == y } -> std::convertible_to<bool>;
						  })
			{
				return *static_cast<const T*>(a) == *static_cast<const T*>(b);
			}
			else
			{
				return false;
			}
		}

		friend class Application;
		friend class Surface;
		friend struct Element;
		friend struct detail::Node;
		friend class detail::HookStore;
		friend class detail::ContextReconcileScope;
	};

	class Context::RenderScope
	{
	public:
		RenderScope(Context& ctx, Surface* surface, detail::NodeId component);
		~RenderScope();

		RenderScope(const RenderScope&) = delete;
		auto operator=(const RenderScope&) -> RenderScope& = delete;
		RenderScope(RenderScope&&) = delete;
		auto operator=(RenderScope&&) -> RenderScope& = delete;

	private:
		Context& _ctx;
		detail::NodeId _component;
		detail::ComponentScope _frame;
	};

	namespace detail
	{
		class ContextReconcileScope
		{
		public:
			ContextReconcileScope(Context& ctx, NodeId parent) : _ctx(ctx)
			{
				_ctx._reconcileAncestors.push_back(parent);
			}

			~ContextReconcileScope()
			{
				_ctx._reconcileAncestors.pop_back();
			}

			ContextReconcileScope(const ContextReconcileScope&) = delete;
			auto operator=(const ContextReconcileScope&)
				-> ContextReconcileScope& = delete;
			ContextReconcileScope(ContextReconcileScope&&) = delete;
			auto operator=(ContextReconcileScope&&)
				-> ContextReconcileScope& = delete;

		private:
			Context& _ctx;
		};
	}

	auto useContext() -> Context*;
}
