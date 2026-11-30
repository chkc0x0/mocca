#include "behaviors/State.h"

namespace mocca::behaviors
{
	auto isReasonDismissal(ChangeReason reason) -> bool
	{
		return reason == ChangeReason::Escape || reason == ChangeReason::OutsidePress;
	}

	auto changeSourceOf(InputSource source) -> ChangeSource
	{
		switch (source)
		{
		case InputSource::Pointer:
			return ChangeSource::Pointer;
		case InputSource::Keyboard:
			return ChangeSource::Keyboard;
		case InputSource::Text:
			return ChangeSource::Text;
		case InputSource::AssistiveTechnology:
			return ChangeSource::AssistiveTechnology;
		case InputSource::Programmatic:
			return ChangeSource::Programmatic;
		}

		return ChangeSource::Programmatic;
	}
}
