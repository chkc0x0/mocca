#include "behaviors/CaretBlink.h"
#include "core/Context.h"
#include "core/Hooks.h"
#include "core/Timer.h"
#include <cmath>
#include <functional>
#include <memory>

namespace mocca::behaviors
{
	struct BlinkState
	{
		TimerId Timer = 0;
		double LastActivityMs = 0.0;
		std::uint64_t Activity = 0;
		bool On = true;
		std::function<void(bool)> Publish;
	};

	auto useCaretBlink(const CaretBlinkOptions& options) -> bool
	{
		auto slot = useRef<std::shared_ptr<BlinkState>>();
		if (slot.Current == nullptr)
		{
			slot.Current = std::make_shared<BlinkState>();
		}

		auto state = slot.Current;
		auto [visible, setVisible] = useState<bool>(true);

		state->On = visible;
		state->Publish = [setVisible](bool on) -> void { setVisible(on); };

		useEffect(
			[state, activity = options.Activity]() -> void
			{
				state->Activity = activity;
				state->LastActivityMs = useContext()->TimeMs();
				state->On = true;
				state->Publish(true);
			},
			deps(options.Activity)
		);

		bool running = options.Enabled && options.Focused && !options.Composing;
		auto period = static_cast<double>(options.PeriodMs);

		useEffect(
			[state, running, period]() -> std::function<void()>
			{
				if (!running || period <= 0.0)
				{
					return {};
				}

				std::weak_ptr<BlinkState> weak = state;
				state->Timer = setInterval(
					period,
					std::function<void()>{
						[weak, period]() -> void
						{
							auto blink = weak.lock();
							if (blink == nullptr)
							{
								return;
							}

							auto idle = useContext()->TimeMs() - blink->LastActivityMs;
							bool on = idle < period ||
									  std::fmod(idle - period, 2.0 * period) <
										  period;
							if (on != blink->On)
							{
								blink->On = on;
								blink->Publish(on);
							}
						}
					}
				);

				return [state]() -> void
				{
					if (state->Timer != 0)
					{
						clearTimer(state->Timer);
						state->Timer = 0;
					}
				};
			},
			deps(running, options.PeriodMs)
		);

		if (!options.Focused || options.Composing)
		{
			return false;
		}

		return options.Enabled ? state->On : true;
	}
}
