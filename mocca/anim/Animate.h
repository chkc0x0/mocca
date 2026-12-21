#pragma once
#include "Presets.h"
#include "style/StyleEntry.h"
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <memory>
#include <span>

namespace mocca
{
	class NodeRef;

	namespace anim
	{
		struct RuntimeAnimationState;

		struct AnimateTarget
		{
		public:
			styles::StyleProperty Prop = styles::StyleProperty::None;
			styles::StyleEntry Goal;
		};

		struct AnimateOptions
		{
		public:
			struct Curve Curve = presets::springs::Smooth;
			float Duration = 0.2F;
			float Delay = 0.0F;
			std::int32_t Repeat = 0;
			enum RepeatType RepeatType = RepeatType::Loop;
			float RepeatDelay = 0.0F;
			bool ForceMotion = false;
			std::function<void()> OnComplete;
		};

		class AnimationHandle
		{
		public:
			AnimationHandle() = default;

			explicit AnimationHandle(
				std::shared_ptr<RuntimeAnimationState> state
			);

			void Stop();
			void Then(std::function<void()> fn);
			[[nodiscard]] auto Finished() const -> bool;
			[[nodiscard]] auto Valid() const -> bool;

		private:
			std::shared_ptr<RuntimeAnimationState> _state;
		};

		auto animate(
			NodeRef* node,
			std::span<const AnimateTarget> targets,
			const AnimateOptions& opts = {}
		) -> AnimationHandle;

		auto animate(
			NodeRef* node,
			std::initializer_list<AnimateTarget> targets,
			const AnimateOptions& opts = {}
		) -> AnimationHandle;

		auto animate(
			NodeRef* node,
			std::initializer_list<styles::StyleEntry> goals,
			const AnimateOptions& opts = {}
		) -> AnimationHandle;

		auto animate(
			NodeRef* node,
			const AnimateTarget& target,
			const AnimateOptions& opts = {}
		) -> AnimationHandle;
	}
}
