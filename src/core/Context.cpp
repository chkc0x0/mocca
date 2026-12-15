#include "core/Context.h"
#include <ranges>
#include "core/Application.h"
#include "core/HookStore.h"
#include "core/Surface.h"
#include "core/HookFrame.h"

namespace mocca
{
	Context::RenderScope::RenderScope(
		Context& ctx,
		Surface* surface,
		detail::NodeId component
	)
		: _ctx(ctx), _component(component),
		  _frame(*ctx._store, surface, component)
	{
		_ctx._renders.push_back({
			.Component = component,
			.Surface = surface,
		});
	}

	Context::RenderScope::~RenderScope()
	{
		_ctx._endRender(_component);
	}

	Context::Context() : _store(std::make_unique<detail::HookStore>())
	{
	}

	Context::~Context() = default;

	auto Context::_beginComponent(detail::NodeId id) -> RenderScope
	{
		return RenderScope{*this, _currentSurface, id};
	}

	auto Context::CreateSurface(const SurfaceDesc& desc) -> Surface*
	{
		mc_assert(
			_currentSurface != nullptr,
			"CreateSurface cant be called outside component render"
		);

		SurfaceDesc d = desc;
		d.Parent = _currentSurface;
		if (detail::hasCurrentFrame())
		{
			d.Context.Parent = _currentSurface;
			d.Context.Anchor = detail::currentFrame().Component;
		}
		return Application::main->RegisterSurface(d);
	}

	void Context::RequestRepaint()
	{
		if (_currentSurface != nullptr)
		{
			_currentSurface->RequestRepaint();
		}
	}

	auto Context::FindNodeById(detail::NodeId id) -> detail::Node*
	{
		if (id == 0 || !_nodes.contains(id))
		{
			return nullptr;
		}

		return _nodes[id];
	}

	void Context::_provide(
		std::uint64_t keyId,
		const void* typeToken,
		std::shared_ptr<const void> value,
		bool (*equals)(const void*, const void*)
	)
	{
		if (_renders.empty())
		{
			return;
		}

		RenderState& state = _renders.back();
		detail::NodeId component = state.Component;

		auto& providers = _providers[component];
		auto it = providers.find(keyId);
		if (it == providers.end())
		{
			providers.emplace(
				keyId,
				ContextValue{
					.Value = std::move(value),
					.TypeToken = typeToken,
					.Equals = equals,
				}
			);
			_invalidateConsumersOfKey(keyId);
		}
		else
		{
			bool changed =
				it->second.TypeToken != typeToken ||
				it->second.Equals == nullptr || equals == nullptr ||
				!it->second.Equals(it->second.Value.get(), value.get());

			it->second = ContextValue{
				.Value = std::move(value),
				.TypeToken = typeToken,
				.Equals = equals,
			};

			if (changed)
			{
				_invalidateConsumersOfProvider(component, keyId);
			}
		}

		state.Provided.insert(keyId);
	}

	auto Context::_resolveProvider(std::uint64_t keyId, bool consume)
		-> detail::NodeId
	{
		const auto& frame = detail::currentFrame();
		detail::NodeId component = frame.Component;
		Surface* surface = frame.CurrentSurface;

		detail::NodeId provider = 0;
		std::unordered_set<detail::NodeId> seen;

		auto check = [&](detail::NodeId id) -> bool
		{
			if (id == 0 || !seen.insert(id).second)
			{
				return false;
			}

			auto it = _providers.find(id);
			if (it != _providers.end() && it->second.contains(keyId))
			{
				provider = id;
				return true;
			}
			return false;
		};

		if (auto* node = FindNodeById(component))
		{
			for (auto* n = node; n != nullptr; n = n->Parent)
			{
				if (check(n->Id))
				{
					break;
				}
			}
		}

		if (provider == 0)
		{
			for (auto& _reconcileAncestor :
				 std::views::reverse(_reconcileAncestors))
			{
				if (check(_reconcileAncestor))
				{
					break;
				}
			}
		}

		if (provider == 0)
		{
			for (auto& _render : std::views::reverse(_renders))
			{
				if (check(_render.Component))
				{
					break;
				}
			}
		}

		Surface* current = surface;
		while (provider == 0 && current != nullptr)
		{
			const auto& anchor = current->GetContextAnchor();
			if (anchor.Parent == nullptr)
			{
				break;
			}

			current = anchor.Parent;
			if (auto* node = FindNodeById(anchor.Anchor))
			{
				for (auto* n = node; n != nullptr; n = n->Parent)
				{
					if (check(n->Id))
					{
						break;
					}
				}
			}
		}

		if (!consume || _renders.empty())
		{
			return provider;
		}

		RenderState& state = _renders.back();
		state.Consumed.insert(keyId);

		auto& record = _consumers[component][keyId];
		record.Component = component;
		record.Provider = provider;
		record.Surface = surface;

		return provider;
	}

	void Context::_endRender(detail::NodeId component)
	{
		if (_renders.empty() || _renders.back().Component != component)
		{
			if (!_renders.empty())
			{
				_renders.pop_back();
			}
			return;
		}

		const RenderState& state = _renders.back();

		auto pit = _providers.find(component);
		if (pit != _providers.end())
		{
			for (auto it = pit->second.begin(); it != pit->second.end();)
			{
				if (!state.Provided.contains(it->first))
				{
					_invalidateConsumersOfProvider(component, it->first);
					it = pit->second.erase(it);
				}
				else
				{
					++it;
				}
			}

			if (pit->second.empty())
			{
				_providers.erase(pit);
			}
		}

		auto cit = _consumers.find(component);
		if (cit != _consumers.end())
		{
			for (auto it = cit->second.begin(); it != cit->second.end();)
			{
				if (!state.Consumed.contains(it->first))
				{
					it = cit->second.erase(it);
				}
				else
				{
					++it;
				}
			}

			if (cit->second.empty())
			{
				_consumers.erase(cit);
			}
		}

		_renders.pop_back();
	}

	void Context::_removeComponents(
		const std::unordered_set<detail::NodeId>& ids
	)
	{
		if (ids.empty())
		{
			return;
		}

		std::vector<ConsumerRecord> marks;
		for (const auto& [Component, Keys] : _consumers)
		{
			if (ids.contains(Component))
			{
				continue;
			}

			for (const auto& [KeyId, Record] : Keys)
			{
				if (ids.contains(Record.Provider))
				{
					marks.push_back(Record);
				}
			}
		}

		for (const auto& record : marks)
		{
			MarkConsumer(record);
		}

		for (detail::NodeId id : ids)
		{
			_providers.erase(id);
			_consumers.erase(id);
		}
	}

	void Context::_invalidateConsumersOfKey(std::uint64_t keyId)
	{
		std::vector<ConsumerRecord> marks;
		for (const auto& [Component, Keys] : _consumers)
		{
			auto it = Keys.find(keyId);
			if (it != Keys.end())
			{
				marks.push_back(it->second);
			}
		}

		for (const auto& record : marks)
		{
			MarkConsumer(record);
		}
	}

	void Context::_invalidateConsumersOfProvider(
		detail::NodeId provider,
		std::uint64_t keyId
	)
	{
		std::vector<ConsumerRecord> marks;
		for (const auto& [Component, Keys] : _consumers)
		{
			auto it = Keys.find(keyId);
			if (it != Keys.end() && it->second.Provider == provider)
			{
				marks.push_back(it->second);
			}
		}

		for (const auto& record : marks)
		{
			MarkConsumer(record);
		}
	}

	void Context::MarkConsumer(const ConsumerRecord& record)
	{
		if (record.Surface == nullptr)
		{
			return;
		}

		record.Surface->MarkComponentDirty(record.Component);
		record.Surface->RequestRepaint();
	}

	void Context::NotifyPrimitive(detail::NodeId provider)
	{
		std::vector<ConsumerRecord> marks;
		for (const auto& [Component, Keys] : _consumers)
		{
			for (const auto& [KeyId, Record] : Keys)
			{
				if (Record.Provider == provider)
				{
					marks.push_back(Record);
				}
			}
		}

		for (const auto& record : marks)
		{
			MarkConsumer(record);
		}
	}
}
