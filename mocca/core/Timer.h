#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <mutex>
#include <unordered_map>
#include <utility>

namespace mocca
{
	using TimerId = std::uint64_t;

	class TimerQueue
	{
	public:
		enum class Kind : std::uint8_t
		{
			Timeout,
			Interval,
			Frame,
		};

		static constexpr std::size_t MaxPerDrain = 64;

		TimerQueue() = default;
		~TimerQueue() = default;

		TimerQueue(const TimerQueue&) = delete;
		auto operator=(const TimerQueue&) -> TimerQueue& = delete;

		auto SetTimeout(double delayMs, std::function<void()> fn) -> TimerId;
		auto SetInterval(double periodMs, std::function<void()> fn) -> TimerId;

		auto RequestFrame(std::function<void()> fn) -> TimerId;

		auto Clear(TimerId id) -> bool;

		[[nodiscard]] auto Has(TimerId id) const -> bool;
		[[nodiscard]] auto Count() const -> std::size_t;

		[[nodiscard]] auto NextDelayMs(double nowMs) const -> double;

		auto FireDue(double nowMs, std::size_t cap = MaxPerDrain)
			-> std::size_t;

		void ClearAll();

	private:
		using Key = std::pair<double, std::uint64_t>;

		struct Entry
		{
			TimerId Id = 0;
			Kind Kind = Kind::Timeout;
			double DeadlineMs = 0.0;
			double PeriodMs = 0.0;
			Key Where;
			std::uint64_t FiredSeq = 0;
			std::function<void()> Fn;
		};

		auto _add(Kind kind, double delayMs, std::function<void()> fn)
			-> TimerId;
		void _arm(Entry& entry, double deadlineMs);
		void _rearm(Entry& entry, double nowMs);
		void _erase(std::unordered_map<TimerId, Entry>::iterator it);

		mutable std::mutex _mutex;
		std::unordered_map<TimerId, Entry> _entries;
		std::map<Key, TimerId> _deadlines;
		TimerId _nextId = 1;
		std::uint64_t _order = 0;
		std::uint64_t _seq = 0;
	};

	auto setTimeout(double delayMs, std::function<void()> fn) -> TimerId;
	auto setInterval(double periodMs, std::function<void()> fn) -> TimerId;
	auto requestFrame(std::function<void()> fn) -> TimerId;
	auto clearTimer(TimerId id) -> bool;
}
