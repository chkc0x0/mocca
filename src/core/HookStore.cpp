#include "core/HookStore.h"
#include "core/Application.h"
#include "core/Context.h"
#include "core/Node.h"
#include "utils/ScopedProfiler.h"

namespace mocca::detail
{
	struct EffectScope
	{
		explicit EffectScope(HookStore& store) : _store(store)
		{
			_store.SetInEffect(true);
		}

		~EffectScope()
		{
			_store.SetInEffect(false);
		}

		EffectScope(const EffectScope&) = delete;
		auto operator=(const EffectScope&) -> EffectScope& = delete;
		EffectScope(EffectScope&&) = delete;
		auto operator=(EffectScope&&) -> EffectScope& = delete;

	private:
		HookStore& _store;
	};

	auto HookStore::_indexHook(NodeId id, std::uint32_t hook) -> void
	{
		_hooksById[id].push_back(hook);
	}

	auto HookStore::Has(NodeId id, std::uint32_t hook) -> bool
	{
		HookKey key{.Id = id, .Hook = hook};
		return _slots.contains(key);
	}

	auto HookStore::GetEffectSlot(NodeId id, std::uint32_t hook) -> EffectSlot&
	{
		HookKey key{.Id = id, .Hook = hook};
		auto it = _slots.find(key);
		if (it == _slots.end())
		{
			it = _slots.emplace(key, std::any(EffectSlot{})).first;
			_indexHook(id, hook);
		}
		return std::any_cast<EffectSlot&>(it->second);
	}

	auto HookStore::GetMemoSlot(NodeId id, std::uint32_t hook) -> MemoSlot&
	{
		HookKey key{.Id = id, .Hook = hook};
		auto it = _slots.find(key);
		if (it == _slots.end())
		{
			it = _slots.emplace(key, std::any(MemoSlot{})).first;
			_indexHook(id, hook);
		}
		return std::any_cast<MemoSlot&>(it->second);
	}

	void HookStore::FlushEffects()
	{
		Context* ctx = Application::main != nullptr ? useContext() : nullptr;

		auto q = std::move(_effectQueue);
		_effectQueue.clear();
		for (auto& effect : q)
		{
			Surface* previous = nullptr;
			if (ctx != nullptr)
			{
				previous = ctx->_currentSurface;
				ctx->_currentSurface = effect.OwningSurface;
			}
			try
			{
				EffectScope scope(*this);
				effect.Callback();
			}
			catch (const std::exception& e)
			{
				mc_error(
					ErrorCode::UserSide,
					"effect threw an exception: {}",
					e.what()
				);
			}
			catch (...)
			{
				mc_error(
					ErrorCode::UserSide,
					"effect threw a non-std exception"
				);
			}

			if (ctx != nullptr)
			{
				ctx->_currentSurface = previous;
			}
		}
	}

	void HookStore::FlushLayoutEffects(Surface* surface)
	{
		Context* ctx = Application::main != nullptr ? useContext() : nullptr;

		std::vector<EffectFunction> kept;
		kept.reserve(_effectQueue.size());
		for (auto& e : _effectQueue)
		{
			if (e.IsLayout &&
				(surface == nullptr || e.OwningSurface == surface))
			{
				Surface* previous = nullptr;
				if (ctx != nullptr)
				{
					previous = ctx->_currentSurface;
					ctx->_currentSurface = e.OwningSurface;
				}
				try
				{
					EffectScope scope(*this);
					e.Callback();
				}
				catch (const std::exception& ex)
				{
					mc_error(
						ErrorCode::UserSide,
						"layout effect threw an exception: {}",
						ex.what()
					);
				}
				catch (...)
				{
					mc_error(
						ErrorCode::UserSide,
						"layout effect threw a non-std exception"
					);
				}

				if (ctx != nullptr)
				{
					ctx->_currentSurface = previous;
				}
			}
			else
			{
				kept.push_back(std::move(e));
			}
		}
		_effectQueue = std::move(kept);
	}

	void HookStore::PushAnimation(NodeId id, std::uint32_t hook, AnimationFn fn)
	{
		for (auto& anim : _animations)
		{
			if (anim.Id == id && anim.Hook == hook)
			{
				anim.Callback = std::move(fn);
				return;
			}
		}
		_animations.push_back(
			{.Id = id, .Hook = hook, .Callback = std::move(fn)}
		);
	}

	auto HookStore::FlushAnimations(double dt) -> std::size_t
	{
		if (_animations.empty())
		{
			return 0;
		}

		std::vector<AnimationFunction> kept;
		kept.reserve(_animations.size());
		for (auto& anim : _animations)
		{
			bool keep = false;
			try
			{
				keep = anim.Callback(dt);
			}
			catch (const std::exception& e)
			{
				mc_error(
					ErrorCode::UserSide,
					"animation threw an exception: {}",
					e.what()
				);
			}
			catch (...)
			{
				mc_error(
					ErrorCode::UserSide,
					"animation threw a non-std exception"
				);
			}

			if (keep)
			{
				kept.push_back(std::move(anim));
			}
		}
		_animations = std::move(kept);
		return _animations.size();
	}

	auto HookStore::ActiveAnimationCount() const -> std::size_t
	{
		return _animations.size();
	}

	auto HookStore::CollectIds(Node* node) -> std::unordered_set<NodeId>
	{
		std::unordered_set<NodeId> ids;
		if (node == nullptr)
		{
			return ids;
		}

		std::vector<Node*> stack{node};
		while (!stack.empty())
		{
			Node* n = stack.back();
			stack.pop_back();

			if (n->IsComponent() || n == node)
			{
				ids.insert(n->Id);
			}

			for (auto& child : n->Children)
			{
				if (child)
				{
					stack.push_back(child.get());
				}
			}

			if (n->Ghosts != nullptr)
			{
				for (auto& ghost : n->Ghosts->Children)
				{
					if (ghost)
					{
						stack.push_back(ghost.get());
					}
				}
			}
		}

		return ids;
	}

	void HookStore::CancelAsync(Node* node)
	{
		mc_profileFunction();

		for (NodeId id : CollectIds(node))
		{
			RunUnmount(id);
		}
	}

	void HookStore::PushReviver(NodeId id, std::function<void()> fn)
	{
		if (fn == nullptr)
		{
			return;
		}

		_revivers[id].push_back(std::move(fn));
	}

	void HookStore::RunRevivers(Node* node)
	{
		mc_profileFunction();

		for (NodeId id : CollectIds(node))
		{
			auto it = _revivers.find(id);
			if (it == _revivers.end())
			{
				continue;
			}

			for (auto& reviver : it->second)
			{
				try
				{
					reviver();
				}
				catch (const std::exception& e)
				{
					mc_error(
						ErrorCode::UserSide,
						"reviver threw: {}",
						e.what()
					);
				}
				catch (...)
				{
					mc_error(
						ErrorCode::UserSide,
						"reviver threw a non-std exception"
					);
				}
			}
		}
	}

	void HookStore::RemoveComponent(Node* node)
	{
		mc_profileFunction();

		if (node == nullptr)
		{
			return;
		}

		std::unordered_set<NodeId> ids = CollectIds(node);
		if (ids.empty())
		{
			return;
		}

		useContext()->_removeComponents(ids);

		std::erase_if(
			_animations,
			[&ids](const AnimationFunction& a) -> auto
			{ return ids.contains(a.Id); }
		);

		std::vector<CleanupFn> cleanups;
		for (const NodeId Id : ids)
		{
			auto bucketIt = _hooksById.find(Id);
			if (bucketIt == _hooksById.end())
			{
				continue;
			}
			for (const std::uint32_t Hook : bucketIt->second)
			{
				auto it = _slots.find(HookKey{.Id = Id, .Hook = Hook});
				if (it == _slots.end())
				{
					continue;
				}
				if (auto* eff = std::any_cast<EffectSlot>(&it->second))
				{
					if (eff->Cleanup)
					{
						cleanups.push_back(std::move(eff->Cleanup));
						eff->Cleanup = nullptr;
					}
				}
			}
		}

		for (auto& cleanup : cleanups)
		{
			try
			{
				cleanup();
			}
			catch (const std::exception& e)
			{
				mc_error(
					ErrorCode::UserSide,
					"cleanup threw during removal: {}",
					e.what()
				);
			}
			catch (...)
			{
				mc_error(
					ErrorCode::UserSide,
					"cleanup threw a non-std exception during removal"
				);
			}
		}

		for (const NodeId Id : ids)
		{
			RunUnmount(Id);
		}

		for (const NodeId Id : ids)
		{
			auto bucketIt = _hooksById.find(Id);
			if (bucketIt == _hooksById.end())
			{
				continue;
			}
			for (const std::uint32_t Hook : bucketIt->second)
			{
				_slots.erase(HookKey{.Id = Id, .Hook = Hook});
			}
			_hooksById.erase(bucketIt);
		}

		for (const NodeId Id : ids)
		{
			_revivers.erase(Id);
		}
	}

	void HookStore::PushEffect(const CleanupFn& fn, Surface* surface)
	{
		_effectQueue.push_back({.Callback = fn, .OwningSurface = surface});
	}

	void HookStore::PushLayoutEffect(const CleanupFn& fn, Surface* surface)
	{
		_effectQueue.push_back({
			.Callback = fn,
			.IsLayout = true,
			.OwningSurface = surface,
		});
	}

	void HookStore::SetMarkDirty(std::function<void(NodeId)> fn)
	{
		_markDirty = std::move(fn);
	}

	void HookStore::PushUnmount(NodeId id, std::function<void()> fn)
	{
		if (fn == nullptr)
		{
			return;
		}

		_unmount[id].push_back(std::move(fn));
	}

	void HookStore::RunUnmount(NodeId id)
	{
		auto it = _unmount.find(id);
		if (it == _unmount.end())
		{
			return;
		}

		auto hooks = std::move(it->second);
		_unmount.erase(it);

		for (auto& hook : hooks)
		{
			try
			{
				hook();
			}
			catch (const std::exception& e)
			{
				mc_error(
					ErrorCode::UserSide,
					"async hook teardown threw: {}",
					e.what()
				);
			}
			catch (...)
			{
				mc_error(
					ErrorCode::UserSide,
					"async hook teardown threw a non-std exception"
				);
			}
		}
	}

	void HookStore::Touch(NodeId id)
	{
		if (_markDirty)
		{
			_markDirty(id);
		}
	}

	void HookStore::ClearDirty()
	{
		_dirtySet.clear();
		_dirtyFromEffect = false;
	}

	void HookStore::InsertDirty(NodeId id)
	{
		_dirtySet.insert(id);
		_lastDirty = id;
	}

	auto HookStore::DirtyCount() const -> size_t
	{
		return _dirtySet.size();
	}

	auto HookStore::LastDirty() const -> uint64_t
	{
		return _lastDirty;
	}
}
