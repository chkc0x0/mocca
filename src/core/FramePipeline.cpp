#include "core/FramePipeline.h"
#include <utility>

namespace mocca
{
	FramePipeline::FramePipeline(Consumer consume)
		: _consumer(std::move(consume))
	{
	}

	void FramePipeline::SetInline(bool inlineConsume)
	{
		_isInline.store(inlineConsume, std::memory_order_relaxed);
	}

	void FramePipeline::Submit(gfx::FramePacket packet)
	{
		bool drainNow = Inline();

		{
			std::scoped_lock lock(_mutex);

			if (packet.Generation == 0)
			{
				packet.Generation = ++_generation;
			}

			if (!drainNow)
			{
				packet.Detach();
			}

			if (_slot.has_value())
			{
				_dropped.fetch_add(1, std::memory_order_relaxed);
			}

			_slot = std::move(packet);
			_submitted.fetch_add(1, std::memory_order_relaxed);
		}

		if (drainNow)
		{
			ConsumePending();
		}
	}

	auto FramePipeline::ConsumePending() -> bool
	{
		gfx::FramePacket packet;

		{
			std::scoped_lock lock(_mutex);
			if (_consuming || !_slot.has_value())
			{
				return false;
			}

			packet = std::move(*_slot);
			_slot.reset();
			_consuming = true;
		}

		struct Idle
		{
			FramePipeline& Self;

			~Idle()
			{
				std::scoped_lock lock(Self._mutex);
				Self._consuming = false;
				Self._consumed.fetch_add(1, std::memory_order_relaxed);
				Self._idle.notify_all();
			}
		} idle{*this};

		_consumer(packet);
		return true;
	}

	void FramePipeline::Flush()
	{
		if (Inline())
		{
			while (ConsumePending())
			{
			}
		}

		std::unique_lock lock(_mutex);
		_idle.wait(lock, [this]() -> auto { return !_consuming; });
	}
}
