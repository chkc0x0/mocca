#pragma once
#include "core/Api.h"
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace mocca::detail
{
	class mc_api StartupTrace
	{
	public:
		static constexpr std::size_t MaxEvents = 256;
		static constexpr std::size_t MaxMetrics = 24;

		enum class Kind : std::uint8_t
		{
			Mark,
			Begin,
			End,
		};

		struct Event
		{
			std::string_view Name;
			double AtMs = 0.0;
			double DurMs = 0.0;
			std::uint16_t Depth = 0;
			Kind Type = Kind::Mark;
		};

		struct Reading
		{
			std::string_view Key;
			double Value = 0.0;
		};

		enum class Target : std::uint8_t
		{
			Off,
			Stdout,
			Stderr,
			Log,
		};

		[[nodiscard]] static auto Way() -> Target;
		[[nodiscard]] static auto Enabled() -> bool
		{
			return Way() != Target::Off;
		}

		static void Mark(std::string_view name);
		static void Metric(std::string_view key, double value);
		static void Report(std::string_view reason);

		[[nodiscard]] static auto Dumped() -> bool;

		[[nodiscard]] static auto Count() -> std::size_t;
		[[nodiscard]] static auto At(std::size_t index) -> const Event&;
		[[nodiscard]] static auto MetricCount() -> std::size_t;
		[[nodiscard]] static auto MetricAt(std::size_t index) -> const Reading&;

		[[nodiscard]] static auto SinceStartMs() -> double;
		[[nodiscard]] static auto SinceLaunchMs() -> double;

		static void Reset();

		class mc_api Span
		{
		public:
			Span() = default;
			explicit Span(std::string_view name);
			~Span();

			Span(const Span&) = delete;
			auto operator=(const Span&) -> Span& = delete;

			Span(Span&& other) noexcept;
			auto operator=(Span&& other) noexcept -> Span&;

		private:
			std::string_view _name;
			bool _open = false;
		};
	};
}
