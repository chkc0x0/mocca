#pragma once
#include "core/Api.h"
#include "core/Context.h"
#include "core/HookFrame.h"
#include "core/HookStore.h"
#include <cstdint>
#include <memory>
#include <string_view>
#include <type_traits>
#include <utility>

namespace mocca::behaviors
{
	using PrimitiveId = std::uint64_t;

	namespace detail
	{
		mc_api auto nextPrimitiveId() -> PrimitiveId;

		struct Access;
	}

	class Primitive
	{
	public:
		Primitive() : _id(detail::nextPrimitiveId())
		{
		}

		Primitive(const Primitive&) = delete;
		auto operator=(const Primitive&) -> Primitive& = delete;

		[[nodiscard]] auto Id() const -> PrimitiveId
		{
			return _id;
		}

		void Notify() const
		{
			if (_ctx != nullptr)
			{
				_ctx->NotifyPrimitive(_provider);
			}
		}

	private:
		friend struct detail::Access;

		PrimitiveId _id;
		Context* _ctx = nullptr;
		::mocca::detail::NodeId _provider = 0;
	};

	namespace detail
	{
		struct Access
		{
			static void Bind(
				Primitive& primitive,
				Context& ctx,
				::mocca::detail::NodeId provider
			)
			{
				primitive._ctx = &ctx;
				primitive._provider = provider;
			}
		};
	}

	template <class T> class PrimitiveKey
	{
	public:
		explicit PrimitiveKey(std::string_view name)
			: Key(name, std::shared_ptr<T>{})
		{
		}

		ContextKey<std::shared_ptr<T>> Key;
	};

	template <class T> class PrimitiveHandle
	{
	public:
		PrimitiveHandle() = default;
		explicit PrimitiveHandle(std::shared_ptr<T> instance)
			: _instance(std::move(instance))
		{
		}

		[[nodiscard]] auto Id() const -> PrimitiveId
		{
			return _instance->Id();
		}

		void Notify() const
		{
			if (_instance != nullptr)
			{
				_instance->Notify();
			}
		}

		[[nodiscard]] auto Instance() const -> T*
		{
			return _instance.get();
		}

		[[nodiscard]] auto Shared() const -> const std::shared_ptr<T>&
		{
			return _instance;
		}

		auto operator->() const -> T*
		{
			return _instance.get();
		}

		auto operator*() const -> T&
		{
			return *_instance;
		}

	private:
		std::shared_ptr<T> _instance;
	};

	template <class T, class Factory>
		requires std::is_invocable_r_v<std::shared_ptr<T>, Factory&>
	auto useProvidePrimitive(const PrimitiveKey<T>& key, Factory&& factory)
		-> PrimitiveHandle<T>
	{
		auto& frame = ::mocca::detail::currentFrame();
		std::uint32_t hook = frame.NextHook++;

		auto& store = *frame.Store;
		if (!store.Has(frame.Component, hook))
		{
			store.Create<std::shared_ptr<T>>(frame.Component, hook, factory());
		}

		auto& instance = store.Get<std::shared_ptr<T>>(frame.Component, hook);

		auto* ctx = useContext();
		detail::Access::Bind(*instance, *ctx, frame.Component);
		ctx->Provide(key.Key, instance);

		return PrimitiveHandle<T>{instance};
	}

	template <class T>
	auto
	useProvidePrimitive(const PrimitiveKey<T>& key, std::shared_ptr<T> instance)
		-> PrimitiveHandle<T>
	{
		return useProvidePrimitive(
			key,
			[instance = std::move(instance)]() -> std::shared_ptr<T>
			{ return instance; }
		);
	}

	template <class T> auto usePrimitive(const PrimitiveKey<T>& key) -> T*
	{
		const auto& instance = useContext()->Get(key.Key);
		return instance.get();
	}

	template <class T>
	auto usePrimitiveNoSubscribe(const PrimitiveKey<T>& key) -> T*
	{
		const auto& instance = useContext()->Peek(key.Key);
		return instance.get();
	}

	template <class T> class PrimitiveRef
	{
	public:
		PrimitiveRef() = default;
		explicit PrimitiveRef(std::weak_ptr<T> instance)
			: _instance(std::move(instance))
		{
		}

		[[nodiscard]] auto Get() const -> T*
		{
			return _instance.lock().get();
		}

		void Notify() const
		{
			if (auto instance = _instance.lock())
			{
				instance->Notify();
			}
		}

	private:
		std::weak_ptr<T> _instance;
	};
}
