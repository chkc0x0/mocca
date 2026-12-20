#pragma once
#include "Easing.h"
#include "Interpolate.h"
#include "Spring.h"
#include <algorithm>
#include <cstdint>
#include <type_traits>
#include <utility>
#include <vector>

namespace mocca::anim
{
	enum class RepeatType : std::uint8_t
	{
		Loop = 0,
		Reverse = 1,
		Mirror = 2,
	};

	struct RecordOptions
	{
	public:
		float Delay = 0.0F;
		std::int32_t Repeat = 0;
		RepeatType RepeatType = RepeatType::Loop;
		float RepeatDelay = 0.0F;
		Easing Easing;
		float InitialVelocity = 0.0F;
		float RestDelta = 1e-3F;
		float RestSpeed = 1e-3F;
	};

	template <typename T> struct Track
	{
	public:
		std::vector<T> Keyframes;
		std::vector<float> Times;
		std::vector<Easing> SegmentEasings;
		float Duration = 0.2F;
		RecordOptions Options;

		T Value{};
		bool Active = false;
		float Elapsed = 0.0F;
		std::int32_t Iteration = 0;
		SpringState Spring{};

		auto Start(const T& from) -> void;
		auto Jump(const T& value) -> void;
		auto Stop() -> void;
		auto Advance(float dt, float speed = 1.0F) -> void;

		[[nodiscard]] auto Settled() const -> bool
		{
			return !Active;
		}

	private:
		enum class Phase : std::uint8_t
		{
			Done = 0,
			Delay = 1,
			Playing = 2,
			RepeatDelay = 3,
		};

		enum class Mode : std::uint8_t
		{
			Forward = 0,
			Reversed = 1,
			Mirrored = 2,
		};

		Phase _phase = Phase::Done;
		Mode _mode = Mode::Forward;
		int _segment = 0;
		float _segmentElapsed = 0.0F;
		float _progress = 0.0F;
		float _pendingDelay = 0.0F;
		float _carry = 0.0F;

		[[nodiscard]] auto _segmentCount() const -> int;
		[[nodiscard]] auto _timeAt(std::size_t index) const -> float;
		[[nodiscard]] auto _span(int forwardIndex) const -> float;
		[[nodiscard]] auto _forwardIndex(int playbackIndex) const -> int;
		[[nodiscard]] auto _segmentIndices(int playbackIndex) const
			-> std::pair<int, int>;
		[[nodiscard]] auto _segmentEasing(int forwardIndex) const
			-> const Easing&;
		[[nodiscard]] auto _modeFor(std::int32_t iteration) const -> Mode;
		[[nodiscard]] auto _easeTween(const Easing& easing, float u) const
			-> float;

		auto _beginIteration(std::int32_t iteration) -> void;
		auto _beginSegment() -> void;
		auto _finishSegment(const Easing& easing) -> void;
		auto _consumeDelay(float& remaining) -> void;
		auto _stepSegment(float& remaining) -> void;
	};

	template <typename I>
		requires std::integral<I>
	constexpr auto stagger(I index, float step) -> float
	{
		if constexpr (std::is_signed_v<I>)
		{
			if (index < 0)
			{
				return 0.0F;
			}
		}
		return static_cast<float>(index) * step;
	}

	template <typename T> auto Track<T>::_segmentCount() const -> int
	{
		return Keyframes.size() >= 2 ? static_cast<int>(Keyframes.size() - 1)
									 : 0;
	}

	template <typename T>
	auto Track<T>::_timeAt(std::size_t index) const -> float
	{
		auto count = Keyframes.size();
		if (Times.size() == count)
		{
			return std::clamp(Times[index], 0.0F, 1.0F);
		}
		if (count < 2)
		{
			return 0.0F;
		}
		return static_cast<float>(index) / static_cast<float>(count - 1);
	}

	template <typename T> auto Track<T>::_span(int forwardIndex) const -> float
	{
		if (forwardIndex < 0 || forwardIndex >= _segmentCount())
		{
			return 0.0F;
		}
		float start = _timeAt(static_cast<std::size_t>(forwardIndex));
		float end = _timeAt(static_cast<std::size_t>(forwardIndex + 1));
		return std::max(0.0F, end - start);
	}

	template <typename T>
	auto Track<T>::_forwardIndex(int playbackIndex) const -> int
	{
		if (_mode == Mode::Forward)
		{
			return playbackIndex;
		}
		return (_segmentCount() - 1) - playbackIndex;
	}

	template <typename T>
	auto Track<T>::_segmentIndices(int playbackIndex) const
		-> std::pair<int, int>
	{
		int fi = _forwardIndex(playbackIndex);
		if (_mode == Mode::Forward)
		{
			return {fi, fi + 1};
		}
		return {fi + 1, fi};
	}

	template <typename T>
	auto Track<T>::_segmentEasing(int forwardIndex) const -> const Easing&
	{
		if (forwardIndex >= 0 &&
			std::cmp_less(forwardIndex ,SegmentEasings.size()))
		{
			return SegmentEasings[static_cast<std::size_t>(forwardIndex)];
		}
		return Options.Easing;
	}

	template <typename T>
	auto Track<T>::_modeFor(std::int32_t iteration) const -> Mode
	{
		if (Options.RepeatType == RepeatType::Loop || (iteration & 1) == 0)
		{
			return Mode::Forward;
		}
		if (Options.RepeatType == RepeatType::Mirror)
		{
			return Mode::Mirrored;
		}
		return Mode::Reversed;
	}

	template <typename T>
	auto Track<T>::_easeTween(const Easing& easing, float u) const -> float
	{
		if (_mode == Mode::Reversed)
		{
			return 1.0F - easing.Sample(1.0F - u);
		}
		return easing.Sample(u);
	}

	template <typename T> auto Track<T>::Jump(const T& value) -> void
	{
		Value = value;
		Active = false;
		Elapsed = 0.0F;
		Iteration = 0;
		_phase = Phase::Done;
		_mode = Mode::Forward;
		_segment = 0;
		_segmentElapsed = 0.0F;
		_progress = 0.0F;
		_pendingDelay = 0.0F;
		_carry = 0.0F;
		Spring = {};
	}

	template <typename T> auto Track<T>::Stop() -> void
	{
		Active = false;
		_phase = Phase::Done;
	}

	template <typename T> auto Track<T>::Start(const T& from) -> void
	{
		Jump(from);
		if (Keyframes.size() < 2)
		{
			if (!Keyframes.empty())
			{
				Value = Keyframes.front();
			}
			return;
		}

		Active = true;
		if (Options.Delay > 0.0F)
		{
			_phase = Phase::Delay;
			_pendingDelay = Options.Delay;
			return;
		}
		_beginIteration(0);
	}

	template <typename T>
	auto Track<T>::_beginIteration(std::int32_t iteration) -> void
	{
		Iteration = iteration;
		_mode = _modeFor(iteration);
		_segment = 0;
		_segmentElapsed = 0.0F;
		_progress = 0.0F;
		_phase = Phase::Playing;
		_carry = iteration == 0 ? Options.InitialVelocity : 0.0F;
		_beginSegment();
	}

	template <typename T> auto Track<T>::_beginSegment() -> void
	{
		_segmentElapsed = 0.0F;
		_progress = 0.0F;
		const auto [fromIndex, toIndex] = _segmentIndices(_segment);
		(void)toIndex;
		Value = Keyframes[static_cast<std::size_t>(fromIndex)];

		int fi = _forwardIndex(_segment);
		const Easing& easing = _segmentEasing(fi);
		if (easing.IsSpring())
		{
			Spring.Reset(_carry);
			Spring.RestDelta = Options.RestDelta;
			Spring.RestSpeed = Options.RestSpeed;
		}
		else
		{
			Spring = {};
		}
		_carry = 0.0F;
	}

	template <typename T> auto Track<T>::_consumeDelay(float& remaining) -> void
	{
		float step = std::min(remaining, _pendingDelay);
		_pendingDelay -= step;
		remaining -= step;
		if (_pendingDelay > 1e-6F)
		{
			return;
		}
		if (_phase == Phase::Delay)
		{
			_beginIteration(0);
		}
		else
		{
			_beginIteration(Iteration + 1);
		}
	}

	template <typename T>
	auto Track<T>::_finishSegment(const Easing& easing) -> void
	{
		const auto [fromIndex, toIndex] = _segmentIndices(_segment);

		if (_segment + 1 < _segmentCount())
		{
			int nextPlayback = _segment + 1;
			int nextFi = _forwardIndex(nextPlayback);
			const Easing& nextEasing = _segmentEasing(nextFi);
			float carry = 0.0F;
			if (easing.IsSpring() && nextEasing.IsSpring())
			{
				const auto [nextFrom, nextTo] = _segmentIndices(nextPlayback);
				float oldDelta = delta(
					Keyframes[static_cast<std::size_t>(fromIndex)],
					Keyframes[static_cast<std::size_t>(toIndex)]
				);
				float newDelta = delta(
					Keyframes[static_cast<std::size_t>(nextFrom)],
					Keyframes[static_cast<std::size_t>(nextTo)]
				);
				if (oldDelta != 0.0F && newDelta != 0.0F)
				{
					carry = Spring.Velocity * (oldDelta / newDelta);
				}
			}

			_segment = nextPlayback;
			_carry = carry;
			_beginSegment();
			return;
		}

		if (Options.Repeat < 0 || Iteration < Options.Repeat)
		{
			if (Options.RepeatDelay > 0.0F)
			{
				_phase = Phase::RepeatDelay;
				_pendingDelay = Options.RepeatDelay;
				_carry = 0.0F;
				return;
			}
			_beginIteration(Iteration + 1);
			return;
		}

		_phase = Phase::Done;
		Active = false;
	}

	template <typename T> auto Track<T>::_stepSegment(float& remaining) -> void
	{
		int fi = _forwardIndex(_segment);
		const Easing& easing = _segmentEasing(fi);
		const auto [fromIndex, toIndex] = _segmentIndices(_segment);
		const T& from = Keyframes[static_cast<std::size_t>(fromIndex)];
		const T& to = Keyframes[static_cast<std::size_t>(toIndex)];

		if (easing.IsSpring())
		{
			_progress = springStep(
				_progress,
				1.0F,
				Spring,
				easing.CurveValue(),
				remaining
			);
			Value = interpolate(from, to, _progress);
			remaining = 0.0F;

			if (springSettled(_progress, 1.0F, Spring))
			{
				Value = to;
				_finishSegment(easing);
			}
			return;
		}

		float segDuration = std::max(0.0F, Duration * _span(fi));
		if (segDuration <= 0.0F)
		{
			Value = to;
			_finishSegment(easing);
			return;
		}

		float left = segDuration - _segmentElapsed;
		float step = std::min(remaining, left);
		_segmentElapsed += step;
		remaining -= step;

		float u = std::clamp(_segmentElapsed / segDuration, 0.0F, 1.0F);
		Value = interpolate(from, to, _easeTween(easing, u));

		if (_segmentElapsed >= segDuration - 1e-6F)
		{
			Value = to;
			_finishSegment(easing);
		}
	}

	template <typename T> auto Track<T>::Advance(float dt, float speed) -> void
	{
		if (!Active || dt <= 0.0F || speed <= 0.0F)
		{
			return;
		}

		float remaining = dt * speed;
		Elapsed += remaining;

		while (remaining > 0.0F && Active)
		{
			switch (_phase)
			{
			case Phase::Delay:
			case Phase::RepeatDelay:
				_consumeDelay(remaining);
				break;
			case Phase::Playing:
				_stepSegment(remaining);
				break;
			case Phase::Done:
				remaining = 0.0F;
				break;
			}
		}
	}
}
