#include "anim/Animate.h"
#include "core/Application.h"
#include "core/Context.h"
#include "core/Node.h"
#include "core/NodeRef.h"
#include "core/Surface.h"
#include "style/StyleBuilder.h"
#include <algorithm>
#include <optional>
#include <utility>

namespace mocca::anim
{
	struct RuntimeAnimationState
	{
	public:
		::mocca::detail::NodeId NodeId = 0;
		std::vector<styles::StyleProperty> Props;
		std::vector<styles::StyleProperty> Pending;
		bool Finished = false;
		bool Stopped = false;
		std::function<void()> OnComplete;
		std::vector<std::function<void()>> ThenCallbacks;
	};

	namespace
	{
		auto CurrentStyleEntry(
			const styles::ComputedStyle& style,
			styles::StyleProperty prop
		) -> std::optional<styles::StyleEntry>
		{
			switch (prop)
			{
#define mc_animatable(name)                                                    \
	case styles::StyleProperty::name:                                          \
		return styles::detail::encodeStyleEntry(                               \
			prop,                                                              \
			style.Get<styles::StyleProperty::name>()                           \
		);
				mc_animatableProperties
#undef mc_animatable
					default : return std::nullopt;
			}
		}

		auto ResolveNode(::mocca::detail::NodeId id) -> ::mocca::detail::Node*
		{
			if (id == 0 || Application::main == nullptr)
			{
				return nullptr;
			}
			auto* node = useContext()->FindNodeById(id);
			if (node == nullptr ||
				node->Life != ::mocca::detail::NodeLife::Alive)
			{
				return nullptr;
			}
			return node;
		}

		void MarkNodeAnimating(::mocca::detail::Node& node)
		{
			node.StyleDirty = true;
			node.MarkStyleUp();

			if (node.Surface != nullptr)
			{
				node.Surface->MarkAnimating();
				node.Surface->RequestRepaint();
			}
		}

		void NotifyComplete(RuntimeAnimationState& s)
		{
			if (s.OnComplete)
			{
				s.OnComplete();
			}

			auto callbacks = std::move(s.ThenCallbacks);

			for (auto& cb : callbacks)
			{
				if (cb)
				{
					cb();
				}
			}
		}

		void PruneSettledProps(
			std::vector<styles::StyleProperty>& pending,
			const std::vector<::mocca::detail::ActiveTransition>& active
		)
		{
			std::erase_if(
				pending,
				[&active](styles::StyleProperty prop) -> bool
				{
					return std::ranges::none_of(
						active,
						[prop](const ::mocca::detail::ActiveTransition& tr)
							-> bool { return tr.Prop == prop; }
					);
				}
			);
		}

		auto WatchAnimation(
			const std::shared_ptr<RuntimeAnimationState>& s,
			const std::vector<::mocca::detail::ActiveTransition>& active
		) -> bool
		{
			PruneSettledProps(s->Pending, active);

			if (!s->Pending.empty())
			{
				return true;
			}

			s->Finished = true;
			NotifyComplete(*s);
			return false;
		}

		void ApplyTarget(
			::mocca::detail::Node& node,
			const AnimateTarget& target,
			const AnimateOptions& opts,
			bool reducedMotion,
			RuntimeAnimationState& state
		)
		{
			styles::StyleEntry goal = target.Goal;
			styles::StyleProperty prop = target.Prop;

			if (prop == styles::StyleProperty::None)
			{
				prop = goal.Prop;
			}

			if (prop == styles::StyleProperty::None ||
				prop == styles::StyleProperty::Transition)
			{
				return;
			}

			goal.Prop = prop;
			node.RuntimeStyle.Add(goal);
			state.Props.push_back(prop);

			if (reducedMotion)
			{
				return;
			}

			node.RuntimeStyle.Add(
				styles::Transition(
					prop,
					opts.Duration,
					opts.Curve,
					opts.Delay,
					opts.Repeat,
					opts.RepeatType,
					opts.RepeatDelay
				)
			);
			state.Pending.push_back(prop);
		}
	}

	AnimationHandle::AnimationHandle(
		std::shared_ptr<RuntimeAnimationState> state
	)
		: _state(std::move(state))
	{
	}

	void AnimationHandle::Stop()
	{
		if (!_state || _state->Finished)
		{
			return;
		}
		_state->Stopped = true;
		_state->Finished = true;
		_state->Pending.clear();

		if (auto* node = ResolveNode(_state->NodeId))
		{
			for (auto prop : _state->Props)
			{
				for (const auto& tr : node->Transitions)
				{
					if (tr.Prop == prop)
					{
						node->DispatchTransitionEvent(
							EventType::TransitionCancel,
							TransitionComplete{
								.Node = node->Id,
								.Property = prop,
								.Sequence = tr.Seq,
							}
						);
						break;
					}
				}
				if (auto entry = CurrentStyleEntry(node->ResolveStyle(), prop);
					entry.has_value())
				{
					entry->Prop = prop;
					node->RuntimeStyle.Add(*entry);
				}
				std::erase_if(
					node->Transitions,
					[prop](const ::mocca::detail::ActiveTransition& t) -> bool
					{ return t.Prop == prop; }
				);
			}
			node->StyleDirty = true;
			node->MarkStyleUp();
			if (node->Surface != nullptr)
			{
				node->Surface->MarkAnimating();
				node->Surface->RequestRepaint();
			}
		}
	}

	void AnimationHandle::Then(std::function<void()> fn)
	{
		if (!_state || !fn)
		{
			return;
		}
		if (_state->Finished)
		{
			if (!_state->Stopped)
			{
				fn();
			}
			return;
		}
		_state->ThenCallbacks.push_back(std::move(fn));
	}

	auto AnimationHandle::Finished() const -> bool
	{
		return !_state || _state->Finished;
	}

	auto AnimationHandle::Valid() const -> bool
	{
		return _state != nullptr;
	}

	auto animate(
		NodeRef* nodeRef,
		std::span<const AnimateTarget> targets,
		const AnimateOptions& opts
	) -> AnimationHandle
	{
		auto state = std::make_shared<RuntimeAnimationState>();
		state->OnComplete = opts.OnComplete;

		if (nodeRef == nullptr || !nodeRef->Valid() ||
			Application::main == nullptr)
		{
			state->Finished = true;
			return AnimationHandle{state};
		}

		auto* node = ResolveNode(nodeRef->Id());
		if (node == nullptr)
		{
			state->Finished = true;
			return AnimationHandle{state};
		}

		state->NodeId = node->Id;
		bool reducedMotion = Application::main->ReducedMotion() &&
								   !opts.ForceMotion;

		for (const auto& target : targets)
		{
			ApplyTarget(*node, target, opts, reducedMotion, *state);
		}

		if (state->Props.empty())
		{
			state->Finished = true;
			return AnimationHandle{state};
		}

		if (reducedMotion)
		{
			state->Finished = true;
			MarkNodeAnimating(*node);

			if (state->OnComplete)
			{
				state->OnComplete();
			}

			return AnimationHandle{state};
		}

		std::weak_ptr<RuntimeAnimationState> weak = state;
		node->RuntimeWatchers.emplace_back(
			[weak](const std::vector<::mocca::detail::ActiveTransition>& active)
				-> bool
			{
				auto s = weak.lock();
				if (!s || s->Finished)
				{
					return false;
				}

				return WatchAnimation(s, active);
			}
		);

		MarkNodeAnimating(*node);

		return AnimationHandle{state};
	}

	auto animate(
		NodeRef* node,
		std::initializer_list<AnimateTarget> targets,
		const AnimateOptions& opts
	) -> AnimationHandle
	{
		return animate(
			node,
			std::span<const AnimateTarget>(targets.begin(), targets.size()),
			opts
		);
	}

	auto animate(
		NodeRef* node,
		std::initializer_list<styles::StyleEntry> goals,
		const AnimateOptions& opts
	) -> AnimationHandle
	{
		std::vector<AnimateTarget> targets;
		targets.reserve(goals.size());
		for (const auto& entry : goals)
		{
			targets.push_back(
				AnimateTarget{
					.Prop = entry.Prop,
					.Goal = entry,
				}
			);
		}
		return animate(
			node,
			std::span<const AnimateTarget>(targets.data(), targets.size()),
			opts
		);
	}

	auto animate(
		NodeRef* node,
		const AnimateTarget& target,
		const AnimateOptions& opts
	) -> AnimationHandle
	{
		return animate(node, std::span<const AnimateTarget>(&target, 1), opts);
	}
}
