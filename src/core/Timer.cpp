#include "core/Timer.h"
#include "core/Application.h"
#include "core/Logger.h"
#include "core/async/Mailbox.h"
#include "utils/ThreadGuard.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <utility>
#include <vector>

namespace mocca
{
	std::atomic<TimerId> nextTimerId{1};

	auto TimerQueue::SetTimeout(double delayMs, std::function<void()> fn)
		-> TimerId
	{
		return _add(Kind::Timeout, delayMs, std::move(fn));
	}

	auto TimerQueue::SetInterval(double periodMs, std::function<void()> fn)
		-> TimerId
	{
		return _add(Kind::Interval, periodMs, std::move(fn));
	}

	auto TimerQueue::RequestFrame(std::function<void()> fn) -> TimerId
	{
		return _add(Kind::Frame, 0.0, std::move(fn));
	}

	auto TimerQueue::_add(Kind kind, double delayMs, std::function<void()> fn)
		-> TimerId
	{
		if (fn == nullptr)
		{
			return 0;
		}

		if (!std::isfinite(delayMs) || delayMs < 0.0)
		{
			delayMs = 0.0;
		}

		std::scoped_lock lock{_mutex};

		Entry entry;
		entry.Id = nextTimerId.fetch_add(1, std::memory_order_relaxed);
		entry.Type = kind;
		entry.DeadlineMs = delayMs;
		entry.PeriodMs = (kind == Kind::Interval) ? delayMs : 0.0;
		entry.Fn = std::move(fn);

		auto id = entry.Id;
		_arm(entry, entry.DeadlineMs);
		_entries.emplace(id, std::move(entry));
		return id;
	}

	void TimerQueue::_arm(Entry& entry, double deadlineMs)
	{
		entry.DeadlineMs = deadlineMs;
		entry.Where = {deadlineMs, ++_order};
		_deadlines[entry.Where] = entry.Id;
	}

	void TimerQueue::_erase(std::unordered_map<TimerId, Entry>::iterator it)
	{
		_deadlines.erase(it->second.Where);
		_entries.erase(it);
	}

	void TimerQueue::_rearm(Entry& entry, double nowMs)
	{
		_deadlines.erase(entry.Where);

		auto period = entry.PeriodMs;
		auto deadline = entry.DeadlineMs + period;

		if (period > 0.0 && deadline <= nowMs)
		{
			auto missed = std::floor((nowMs - deadline) / period) + 1.0;
			deadline += missed * period;
		}

		_arm(entry, deadline);
	}

	auto TimerQueue::Clear(TimerId id) -> bool
	{
		if (id == 0)
		{
			return false;
		}

		std::scoped_lock lock{_mutex};
		auto it = _entries.find(id);
		if (it == _entries.end())
		{
			return false;
		}

		_erase(it);
		return true;
	}

	auto TimerQueue::Has(TimerId id) const -> bool
	{
		std::scoped_lock lock{_mutex};
		return _entries.contains(id);
	}

	auto TimerQueue::Count() const -> std::size_t
	{
		std::scoped_lock lock{_mutex};
		return _entries.size();
	}

	auto TimerQueue::NextDelayMs(double nowMs) const -> double
	{
		std::scoped_lock lock{_mutex};
		if (_deadlines.empty())
		{
			return -1;
		}

		return std::max(0.0, _deadlines.begin()->first.first - nowMs);
	}

	void TimerQueue::ClearAll()
	{
		std::scoped_lock lock{_mutex};
		_entries.clear();
		_deadlines.clear();
	}

	auto TimerQueue::FireDue(double nowMs, std::size_t cap) -> std::size_t
	{
		std::size_t fired = 0;
		auto seq = ++_seq;
		std::vector<TimerId> due;

		while (fired < cap)
		{
			due.clear();

			{
				std::scoped_lock lock{_mutex};

				for (const auto& [Where, Id] : _deadlines)
				{
					if (Where.first > nowMs)
					{
						break;
					}

					auto it = _entries.find(Id);
					if (it == _entries.end() || it->second.FiredSeq == seq)
					{
						continue;
					}

					due.push_back(Id);
				}
			}

			if (due.empty())
			{
				break;
			}

			for (auto id : due)
			{
				if (fired >= cap)
				{
					break;
				}

				std::function<void()> fn;

				{
					std::scoped_lock lock{_mutex};

					auto it = _entries.find(id);
					if (it == _entries.end() || it->second.FiredSeq == seq)
					{
						continue;
					}

					auto& entry = it->second;
					entry.FiredSeq = seq;
					fn = entry.Fn;

					if (entry.Type == Kind::Interval)
					{
						_rearm(entry, nowMs);
					}
					else
					{
						_erase(it);
					}
				}

				fired++;

				if (fn)
				{
					fn();
				}
			}
		}

		return fired;
	}

	auto timerQueue() -> TimerQueue*
	{
		mc_assert(
			Application::main != nullptr,
			"timers need a running application instance"
		);

		if (Application::main == nullptr)
		{
			return nullptr;
		}

		return &Application::main->Timers();
	}

	auto
	schedule(TimerQueue::Kind kind, double delayMs, std::function<void()> fn)
		-> TimerId
	{
		auto* queue = timerQueue();
		if (queue == nullptr)
		{
			return 0;
		}

		TimerId id = 0;
		switch (kind)
		{
		case TimerQueue::Kind::Interval:
			id = queue->SetInterval(delayMs, std::move(fn));
			break;
		case TimerQueue::Kind::Frame:
			id = queue->RequestFrame(std::move(fn));
			break;
		default:
			id = queue->SetTimeout(delayMs, std::move(fn));
			break;
		}

		if (id != 0 && !detail::ThreadGuard::IsUiThread())
		{
			async::postToMain([]() -> void {});
		}

		return id;
	}

	auto setTimeout(double delayMs, std::function<void()> fn) -> TimerId
	{
		return schedule(TimerQueue::Kind::Timeout, delayMs, std::move(fn));
	}

	auto setInterval(double periodMs, std::function<void()> fn) -> TimerId
	{
		return schedule(TimerQueue::Kind::Interval, periodMs, std::move(fn));
	}

	auto requestFrame(std::function<void()> fn) -> TimerId
	{
		return schedule(TimerQueue::Kind::Frame, 0.0, std::move(fn));
	}

	auto clearTimer(TimerId id) -> bool
	{
		auto* queue = timerQueue();
		return queue != nullptr && queue->Clear(id);
	}
}
