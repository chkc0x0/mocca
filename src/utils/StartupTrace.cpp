#include "utils/StartupTrace.h"
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <time.h>
#ifdef __linux__
#	include <unistd.h>
#endif

namespace mocca::detail
{
	constexpr std::size_t MaxDepth = 64;

	struct TraceState
	{
		std::mutex Mutex;
		std::array<StartupTrace::Event, StartupTrace::MaxEvents> Events{};
		std::size_t EventCount = 0;
		std::uint64_t Dropped = 0;

		std::array<StartupTrace::Reading, StartupTrace::MaxMetrics> Metrics{};
		std::size_t MetricCount = 0;

		std::array<double, MaxDepth> BeginAt{};
		std::uint16_t Depth = 0;

		double FirstMs = 0.0;
		bool HasFirst = false;
		bool Dumped = false;

		double ExecMs = 0.0;
		bool HasExec = false;
		bool ExecResolved = false;
	};

	auto state() -> TraceState&
	{
		static TraceState state;
		return state;
	}

	auto nowMs() -> double
	{
		timespec ts{};
#ifdef CLOCK_BOOTTIME
		clock_gettime(CLOCK_BOOTTIME, &ts);
#else
		clock_gettime(CLOCK_MONOTONIC, &ts);
#endif
		return (static_cast<double>(ts.tv_sec) * 1000.0) +
			   (static_cast<double>(ts.tv_nsec) / 1.0e6);
	}

	auto elapsedFromFirstMs(TraceState& s) -> double
	{
		return s.HasFirst ? nowMs() - s.FirstMs : 0.0;
	}

	auto elapsedFromLaunchMs(TraceState& s) -> double
	{
		return s.HasExec ? nowMs() - s.ExecMs : elapsedFromFirstMs(s);
	}

	auto resolveExecMs(TraceState& s) -> void
	{
		if (s.ExecResolved)
		{
			return;
		}
		s.ExecResolved = true;

#ifdef __linux__
		FILE* f = fopen("/proc/self/stat", "r");
		if (f == nullptr)
		{
			return;
		}

		std::array<char, 2048> buf{};
		auto n = fread(buf.data(), 1, buf.size() - 1, f);
		fclose(f);
		if (n == 0)
		{
			return;
		}

		std::string rest{buf.data(), n};
		auto close = rest.rfind(')');
		if (close == std::string::npos)
		{
			return;
		}
		rest = rest.substr(close + 1);

		unsigned field = 3;
		std::size_t i = 0;
		unsigned long long starttime = 0;
		while (i < rest.size() && field <= 22)
		{
			while (i < rest.size() && rest[i] == ' ')
			{
				++i;
			}
			auto start = i;
			while (i < rest.size() && rest[i] != ' ' && rest[i] != '\n')
			{
				++i;
			}
			if (start == i)
			{
				break;
			}
			if (field == 22)
			{
				starttime = std::strtoull(
					rest.substr(start, i - start).c_str(),
					nullptr,
					10
				);
				break;
			}
			++field;
		}

		long ticks = sysconf(_SC_CLK_TCK);
		if (starttime != 0 && ticks > 0)
		{
			s.ExecMs = static_cast<double>(starttime) * 1000.0 /
					   static_cast<double>(ticks);
			s.HasExec = true;
		}
#endif
	}

	auto streamOf(StartupTrace::Target t) -> FILE*
	{
		return (t == StartupTrace::Target::Stderr) ? stderr : stdout;
	}

	auto live() -> bool
	{
		return StartupTrace::Way() == StartupTrace::Target::Log;
	}

	auto
	stampLocked(TraceState& s, std::string_view name, StartupTrace::Kind kind)
		-> StartupTrace::Event*
	{
		auto now = nowMs();
		if (!s.HasFirst)
		{
			s.HasFirst = true;
			s.FirstMs = now;
			resolveExecMs(s);
		}

		if (s.EventCount >= StartupTrace::MaxEvents)
		{
			++s.Dropped;
			return nullptr;
		}

		auto& ev = s.Events[s.EventCount++];
		ev.Name = name;
		ev.AtMs = now - s.FirstMs;
		ev.DurMs = 0.0;
		ev.Type = kind;
		ev.Depth = s.Depth;

		if (kind == StartupTrace::Kind::Begin)
		{
			if (s.Depth < MaxDepth)
			{
				s.BeginAt[s.Depth] = ev.AtMs;
			}
			if (s.Depth < MaxDepth - 1)
			{
				++s.Depth;
			}
		}
		else if (kind == StartupTrace::Kind::End)
		{
			if (s.Depth > 0)
			{
				--s.Depth;
			}
			ev.Depth = s.Depth;
			ev.DurMs = ev.AtMs - s.BeginAt[s.Depth];
		}

		return &ev;
	}

	auto closeSpan(std::string_view name) -> void
	{
		if (!StartupTrace::Enabled())
		{
			return;
		}

		auto& s = state();
		std::scoped_lock lock{s.Mutex};
		auto* ev = stampLocked(s, name, StartupTrace::Kind::End);

		if (live() && ev != nullptr)
		{
			fprintf(
				stderr,
				"[startup] %8.3f  < %.*s  (%.3f ms)\n",
				ev->AtMs,
				static_cast<int>(name.size()),
				name.data(),
				ev->DurMs
			);
			fflush(stderr);
		}
	}

	auto StartupTrace::Way() -> Target
	{
		static const Target Way = []() -> Target
		{
			const char* raw = std::getenv("MC_STARTUP_TRACE");
			if (raw == nullptr || raw[0] == '\0' || std::strcmp(raw, "0") == 0)
			{
				return Target::Off;
			}
			if (std::strcmp(raw, "stderr") == 0)
			{
				return Target::Stderr;
			}
			if (std::strcmp(raw, "log") == 0)
			{
				return Target::Log;
			}
			return Target::Stdout;
		}();

		return Way;
	}

	void StartupTrace::Mark(std::string_view name)
	{
		if (!Enabled())
		{
			return;
		}

		auto& s = state();
		std::scoped_lock lock{s.Mutex};
		auto* ev = stampLocked(s, name, Kind::Mark);

		if (live() && ev != nullptr)
		{
			fprintf(
				stderr,
				"[startup] %8.3f  | %.*s\n",
				ev->AtMs,
				static_cast<int>(name.size()),
				name.data()
			);
			fflush(stderr);
		}
	}

	void StartupTrace::Metric(std::string_view key, double value)
	{
		if (!Enabled())
		{
			return;
		}

		auto& s = state();
		std::scoped_lock lock{s.Mutex};
		if (s.MetricCount >= MaxMetrics)
		{
			return;
		}
		s.Metrics[s.MetricCount++] = {.Key = key, .Value = value};
	}

	void StartupTrace::Report(std::string_view reason)
	{
		if (!Enabled())
		{
			return;
		}

		auto& s = state();
		std::scoped_lock lock{s.Mutex};
		if (s.Dumped)
		{
			return;
		}
		s.Dumped = true;

		auto* out = streamOf(Way());

		fprintf(out, "# startup trace\n");
		fprintf(
			out,
			"ttfp_reason=%.*s\n",
			static_cast<int>(reason.size()),
			reason.data()
		);
		fprintf(out, "ttfp_from_launch_ms=%.3f\n", elapsedFromLaunchMs(s));
		fprintf(out, "ttfp_from_first_mark_ms=%.3f\n", elapsedFromFirstMs(s));
		fprintf(out, "ttfp_events=%zu\n", s.EventCount);
		if (s.Dropped != 0)
		{
			fprintf(
				out,
				"ttfp_truncated=%llu\n",
				static_cast<unsigned long long>(s.Dropped)
			);
		}

		for (std::size_t i = 0; i < s.MetricCount; ++i)
		{
			fprintf(
				out,
				"%.*s=%.3f\n",
				static_cast<int>(s.Metrics[i].Key.size()),
				s.Metrics[i].Key.data(),
				s.Metrics[i].Value
			);
		}

		fprintf(out, "#\n");
		fprintf(out, "#  %-3s %10s %9s %5s  event\n", "i", "ms", "delta", "d");

		double prev = 0.0;
		for (std::size_t i = 0; i < s.EventCount; ++i)
		{
			const auto& ev = s.Events[i];

			char indent[(2 * MaxDepth) + 2];
			std::size_t pad = static_cast<std::size_t>(ev.Depth) * 2;
			pad = std::min(pad, sizeof(indent) - 2);
			std::memset(indent, ' ', pad);
			const char* sigil = "|";
			if (ev.Type == Kind::Begin)
			{
				sigil = ">";
			}
			else if (ev.Type == Kind::End)
			{
				sigil = "<";
			}

			fprintf(
				out,
				"  %-3zu %10.3f %9.3f %5u  %s%s %.*s",
				i,
				ev.AtMs,
				ev.AtMs - prev,
				static_cast<unsigned>(ev.Depth),
				std::string(indent, pad).c_str(),
				sigil,
				static_cast<int>(ev.Name.size()),
				ev.Name.data()
			);
			if (ev.Type == Kind::End)
			{
				fprintf(out, "  (%.3f ms)", ev.DurMs);
			}
			fprintf(out, "\n");
			prev = ev.AtMs;
		}

		fflush(out);
	}

	auto StartupTrace::Dumped() -> bool
	{
		auto& s = state();
		std::scoped_lock lock{s.Mutex};
		return s.Dumped;
	}

	auto StartupTrace::Count() -> std::size_t
	{
		auto& s = state();
		std::scoped_lock lock{s.Mutex};
		return s.EventCount;
	}

	auto StartupTrace::At(std::size_t index) -> const Event&
	{
		static const Event Empty{};
		auto& s = state();
		std::scoped_lock lock{s.Mutex};
		if (index >= s.EventCount)
		{
			return Empty;
		}
		return s.Events[index];
	}

	auto StartupTrace::MetricCount() -> std::size_t
	{
		auto& s = state();
		std::scoped_lock lock{s.Mutex};
		return s.MetricCount;
	}

	auto StartupTrace::MetricAt(std::size_t index) -> const Reading&
	{
		static const Reading Empty{};
		auto& s = state();
		std::scoped_lock lock{s.Mutex};
		if (index >= s.MetricCount)
		{
			return Empty;
		}
		return s.Metrics[index];
	}

	auto StartupTrace::SinceStartMs() -> double
	{
		auto& s = state();
		std::scoped_lock lock{s.Mutex};
		return elapsedFromFirstMs(s);
	}

	auto StartupTrace::SinceLaunchMs() -> double
	{
		auto& s = state();
		std::scoped_lock lock{s.Mutex};
		return elapsedFromLaunchMs(s);
	}

	void StartupTrace::Reset()
	{
		auto& s = state();
		std::scoped_lock lock{s.Mutex};
		s.EventCount = 0;
		s.Dropped = 0;
		s.MetricCount = 0;
		s.Depth = 0;
		s.HasFirst = false;
		s.FirstMs = 0.0;
		s.Dumped = false;
	}

	StartupTrace::Span::Span(std::string_view name) : _name{name}
	{
		if (!Enabled())
		{
			return;
		}

		auto& s = state();
		std::scoped_lock lock{s.Mutex};
		auto* ev = stampLocked(s, name, Kind::Begin);
		_open = true;

		if (live() && ev != nullptr)
		{
			fprintf(
				stderr,
				"[startup] %8.3f  > %.*s\n",
				ev->AtMs,
				static_cast<int>(name.size()),
				name.data()
			);
			fflush(stderr);
		}
	}

	StartupTrace::Span::~Span()
	{
		if (_open)
		{
			closeSpan(_name);
		}
	}

	StartupTrace::Span::Span(Span&& other) noexcept
		: _name{other._name}, _open{other._open}
	{
		other._open = false;
	}

	auto StartupTrace::Span::operator=(Span&& other) noexcept -> Span&
	{
		if (this == &other)
		{
			return *this;
		}

		if (_open)
		{
			closeSpan(_name);
		}

		_name = other._name;
		_open = other._open;
		other._open = false;
		return *this;
	}
}
