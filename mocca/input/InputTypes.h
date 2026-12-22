#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace mocca
{
	enum class FocusReason : uint8_t
	{
		Pointer,
		Keyboard,
		Programmatic,
		AssistiveTechnology,
	};

	struct FocusEvent
	{
		FocusReason Reason = FocusReason::Programmatic;
	};

	enum class InputSource : uint8_t
	{
		Pointer,
		Keyboard,
		Text,
		AssistiveTechnology,
		Programmatic,
	};

	enum class A11yAction : uint8_t
	{
		Click,
		Focus,
		Blur,
		Expand,
		Collapse,
		Increment,
		Decrement,
		SetValue,
		Custom,
	};

	enum class ActivationSource : uint8_t
	{
		Keyboard,
		AssistiveTechnology,
		Programmatic,
	};

	struct ActivateEvent
	{
		ActivationSource Source = ActivationSource::Programmatic;
		bool StopPropagation = false;
	};

	struct A11yActionEvent
	{
		A11yAction Action = A11yAction::Click;
		std::string Value;
		double NumericValue = 0.0;
		bool StopPropagation = false;
	};

	enum class ScrollSource : uint8_t
	{
		Wheel,
		Keyboard,
		Drag,
		Track,
		Programmatic,
	};

	struct ScrollEvent
	{
		float OffsetX = 0.0F;
		float OffsetY = 0.0F;
		float MaxX = 0.0F;
		float MaxY = 0.0F;
		float ViewportWidth = 0.0F;
		float ViewportHeight = 0.0F;
		float ContentWidth = 0.0F;
		float ContentHeight = 0.0F;
		ScrollSource Source = ScrollSource::Programmatic;

		[[nodiscard]] auto OverflowX() const -> bool
		{
			return MaxX > 0.5F;
		}

		[[nodiscard]] auto OverflowY() const -> bool
		{
			return MaxY > 0.5F;
		}
	};

	struct Modifiers
	{
		bool Shift = false;
		bool Ctrl = false;
		bool Alt = false;
		bool Meta = false;
	};

	enum class PrimaryModifier : uint8_t
	{
		Ctrl,
		Meta,
	};

	enum class CursorShapeType : uint8_t
	{
		None,
		Default,
		ContextMenu,
		Help,
		Pointer,
		Progress,
		Wait,
		Cell,
		Crosshair,
		Text,
		VerticalText, //?
		Alias,
		Copy,
		Move,
		NoDrop,
		NotAllowed,
		Grab,
		Grabbing,
		ResizeE,
		ResizeN,
		ResizeNE,
		ResizeNW,
		ResizeS,
		ResizeSE,
		ResizeSW,
		ResizeW,
		ResizeH,
		ResizeV,
		ResizeNESW,
		ResizeNWSE,
		ResizeCol,
		ResizeRow,
		ResizeAll, // so many resizings oh my god
		ScrollAll,
		ZoomIn,
		ZoomOut,
		DndAsk,
		AllResize,
	};

	enum class KeyCode : uint8_t
	{
		Unknown = 0,
		A = 4,
		B = 5,
		C = 6,
		D = 7,
		E = 8,
		F = 9,
		G = 10,
		H = 11,
		I = 12,
		J = 13,
		K = 14,
		L = 15,
		M = 16,
		N = 17,
		O = 18,
		P = 19,
		Q = 20,
		R = 21,
		S = 22,
		T = 23,
		U = 24,
		V = 25,
		W = 26,
		X = 27,
		Y = 28,
		Z = 29,
		Num0 = 30,
		Num1 = 31,
		Num2 = 32,
		Num3 = 33,
		Num4 = 34,
		Num5 = 35,
		Num6 = 36,
		Num7 = 37,
		Num8 = 38,
		Num9 = 39,
		Escape = 41,
		Enter = 43,
		Tab = 44,
		Backspace = 45,
		Space = 48,
		Grave = 53,
		CapsLock = 57,
		Insert = 73,
		Home = 74,
		PageUp = 75,
		Delete = 76,
		End = 77,
		PageDown = 78,
		Left = 80,
		Right = 81,
		Up = 82,
		Down = 83,
		LShift = 225,
		RShift = 226,
		LCtrl = 227,
		RCtrl = 228,
		LAlt = 229,
		RAlt = 230,
		LSuper = 231,
		RSuper = 232,
	};

	enum class PointerDevice : std::uint8_t
	{
		Mouse,
		Touch,
		Pen,
	};

	struct PointerEvent
	{
	public:
		enum class Type : char
		{
			Down,
			Up,
			Move,
			Enter,
			Leave,
			Scroll,
			Cancel,
		};

		Type EventType = Type::Down;
		float X = 0.0F;
		float Y = 0.0F;
		int Button = 0;
		float ScrollX = 0.0F;
		float ScrollY = 0.0F;
		Modifiers Mods{};
		bool StopPropagation = false;
		bool PreventDefault = false;
		std::uint32_t PointerId = 0;
		PointerDevice Device = PointerDevice::Mouse;
		bool IsPrimary = true;
		float Pressure = 0.0F;
	};

	struct PinchEvent
	{
	public:
		enum class Type : char
		{
			Begin,
			Update,
			End,
		};

		Type EventType = Type::Update;
		float Scale = 1.0F;
		float X = 0.0F;
		float Y = 0.0F;
		bool StopPropagation = false;
		bool PreventDefault = false;
	};

	struct KeyEvent
	{
	public:
		enum class Type : char
		{
			Down,
			Repeat,
			Up,
		};

		Type EventType = Type::Down;
		KeyCode Code = KeyCode::Unknown;
		Modifiers Mods{};
		bool StopPropagation = false;
		bool PreventDefault = false;
	};

	struct TextEvent
	{
	public:
		enum class Type : char
		{
			Commit,
			Preedit,
		};

		Type EventType = Type::Commit;
		std::string Text;
		std::size_t PreeditCursorBegin = 0;
		std::size_t PreeditCursorEnd = 0;
		bool StopPropagation = false;
	};

	struct SurfaceEvent
	{
	public:
		enum class Type : char
		{
			Resize,
			Close,
			FocusGained,
			FocusLost,
			DPIChange,
			RootBoundsChanged,
		};

		Type EventType = Type::Resize;
		float Data1 = 0.0F;
		float Data2 = 0.0F;
	};

	struct InputBatch
	{
	public:
		std::vector<PointerEvent> Pointer;
		std::vector<PinchEvent> Pinch;
		std::vector<KeyEvent> Keyboard;
		std::vector<TextEvent> Text;
		std::vector<SurfaceEvent> Surface;

		void Clear()
		{
			Pointer.clear();
			Pinch.clear();
			Keyboard.clear();
			Text.clear();
			Surface.clear();
		}
	};
}
