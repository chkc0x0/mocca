#pragma once
#include "gfx/FramePacket.h"
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>

namespace mocca
{
	class FramePipeline
	{
	public:
		using Consumer = std::function<void(gfx::FramePacket&)>;

		explicit FramePipeline(Consumer consume);

		void SetInline(bool inlineConsume);
		[[nodiscard]] auto Inline() const -> bool
		{
			return _isInline.load(std::memory_order_relaxed);
		}

		void Submit(gfx::FramePacket packet);
		auto ConsumePending() -> bool;
		void Flush();

		[[nodiscard]] auto Submitted() const -> std::uint64_t
		{
			return _submitted.load(std::memory_order_relaxed);
		}

		[[nodiscard]] auto Consumed() const -> std::uint64_t
		{
			return _consumed.load(std::memory_order_relaxed);
		}

		[[nodiscard]] auto Dropped() const -> std::uint64_t
		{
			return _dropped.load(std::memory_order_relaxed);
		}

	private:
		Consumer _consumer;
		std::mutex _mutex;
		std::condition_variable _idle;
		std::optional<gfx::FramePacket> _slot;
		std::atomic<bool> _isInline {true};
		std::atomic<std::uint64_t> _submitted{0};
		std::atomic<std::uint64_t> _consumed{0};
		std::atomic<std::uint64_t> _dropped{0};
		std::uint64_t _generation = 0;
		bool _consuming = false;
	};
}
