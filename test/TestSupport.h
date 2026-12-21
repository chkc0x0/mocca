#pragma once
#include "a11y/Snapshot.h"
#include "core/Application.h"
#include "gfx/DrawCommands.h"
#include "core/Element.h"
#include "input/InputTypes.h"
#include "style/StyleBuilder.h"
#include "style/StyleHelpers.h"
#include "gtest/gtest.h"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace mtest
{
	using Commands = std::span<const mocca::gfx::cmds::DrawCommand>;

	inline auto countOf(const Commands& cmds, auto pred) -> int
	{
		int n = 0;
		for (const auto& c : cmds)
		{
			if (pred(c))
			{
				n++;
			}
		}
		return n;
	}

	inline auto rectCount(const Commands& cmds) -> int
	{
		return countOf(
			cmds,
			[](const auto& c) -> auto
			{
				return std::get_if<mocca::gfx::cmds::DrawRectCmd>(&c) !=
						   nullptr ||
					   std::get_if<mocca::gfx::cmds::DrawRRectCmd>(&c) !=
						   nullptr ||
					   std::get_if<mocca::gfx::cmds::DrawDRRectCmd>(&c) !=
						   nullptr;
			}
		);
	}

	inline auto paintOf(const mocca::gfx::cmds::DrawCommand& c)
		-> const mocca::gfx::Paint*
	{
		if (const auto* r = std::get_if<mocca::gfx::cmds::DrawRectCmd>(&c))
		{
			return &r->Paint;
		}
		if (const auto* rr = std::get_if<mocca::gfx::cmds::DrawRRectCmd>(&c))
		{
			return &rr->Paint;
		}
		if (const auto* dr = std::get_if<mocca::gfx::cmds::DrawDRRectCmd>(&c))
		{
			return &dr->Paint;
		}
		return nullptr;
	}

	inline auto rectHasColor(const Commands& cmds, mocca::Color color) -> bool
	{
		return std::ranges::any_of(
			cmds,
			[color](const auto& c) -> auto
			{
				const auto* paint = paintOf(c);
				return paint != nullptr && paint->Color == color;
			}
		);
	}

	inline auto firstFillColor(const Commands& cmds) -> mocca::Color
	{
		for (const auto& c : cmds)
		{
			const auto* paint = paintOf(c);
			if (paint != nullptr &&
				paint->Style != mocca::gfx::PaintStyle::Stroke)
			{
				return paint->Color;
			}
		}
		return mocca::colors::Transparent;
	}

	inline auto firstBorderColor(const Commands& cmds) -> mocca::Color
	{
		for (const auto& c : cmds)
		{
			if (const auto* dr =
					std::get_if<mocca::gfx::cmds::DrawDRRectCmd>(&c))
			{
				return dr->Paint.Color;
			}

			const auto* paint = paintOf(c);
			if (paint != nullptr &&
				paint->Style != mocca::gfx::PaintStyle::Fill)
			{
				return paint->Color;
			}
		}
		return mocca::colors::Transparent;
	}

	inline auto firstRect(const Commands& cmds)
		-> const mocca::gfx::cmds::DrawRectCmd*
	{
		for (const auto& c : cmds)
		{
			if (const auto* r = std::get_if<mocca::gfx::cmds::DrawRectCmd>(&c))
			{
				return r;
			}
		}
		return nullptr;
	}

	inline auto firstRRect(const Commands& cmds)
		-> const mocca::gfx::cmds::DrawRRectCmd*
	{
		for (const auto& c : cmds)
		{
			if (const auto* r = std::get_if<mocca::gfx::cmds::DrawRRectCmd>(&c))
			{
				return r;
			}
		}
		return nullptr;
	}

	inline auto firstDRRect(const Commands& cmds)
		-> const mocca::gfx::cmds::DrawDRRectCmd*
	{
		for (const auto& c : cmds)
		{
			if (const auto* dr =
					std::get_if<mocca::gfx::cmds::DrawDRRectCmd>(&c))
			{
				return dr;
			}
		}
		return nullptr;
	}

	inline auto imageCount(const Commands& cmds) -> int
	{
		return countOf(
			cmds,
			[](const auto& c) -> auto
			{
				return std::get_if<mocca::gfx::cmds::DrawImageCmd>(&c) !=
					   nullptr;
			}
		);
	}

	inline auto firstImage(const Commands& cmds)
		-> const mocca::gfx::cmds::DrawImageCmd*
	{
		for (const auto& c : cmds)
		{
			if (const auto* image =
					std::get_if<mocca::gfx::cmds::DrawImageCmd>(&c))
			{
				return image;
			}
		}
		return nullptr;
	}

	inline auto firstText(const Commands& cmds)
		-> const mocca::gfx::cmds::DrawTextCmd*
	{
		for (const auto& c : cmds)
		{
			if (const auto* t = std::get_if<mocca::gfx::cmds::DrawTextCmd>(&c))
			{
				return t;
			}
		}
		return nullptr;
	}

	inline auto textCount(const Commands& cmds) -> int
	{
		return countOf(
			cmds,
			[](const auto& c) -> auto
			{
				return std::get_if<mocca::gfx::cmds::DrawTextCmd>(&c) !=
					   nullptr;
			}
		);
	}

	inline auto lastText(const Commands& cmds) -> std::string
	{
		for (const auto& c : cmds)
		{
			if (const auto* t = std::get_if<mocca::gfx::cmds::DrawTextCmd>(&c))
			{
				return t->Content;
			}
		}
		return {};
	}

	inline auto saveCount(const Commands& cmds) -> int
	{
		return countOf(
			cmds,
			[](const auto& c) -> auto
			{ return std::get_if<mocca::gfx::cmds::SaveCmd>(&c) != nullptr; }
		);
	}

	inline auto restoreCount(const Commands& cmds) -> int
	{
		return countOf(
			cmds,
			[](const auto& c) -> auto
			{ return std::get_if<mocca::gfx::cmds::RestoreCmd>(&c) != nullptr; }
		);
	}

	inline auto clipRectCount(const Commands& cmds) -> int
	{
		return countOf(
			cmds,
			[](const auto& c) -> auto
			{
				return std::get_if<mocca::gfx::cmds::ClipRectCmd>(&c) !=
					   nullptr;
			}
		);
	}

	inline auto clipRRectCount(const Commands& cmds) -> int
	{
		return countOf(
			cmds,
			[](const auto& c) -> auto
			{
				return std::get_if<mocca::gfx::cmds::ClipRRectCmd>(&c) !=
					   nullptr;
			}
		);
	}

	inline auto concatCount(const Commands& cmds) -> int
	{
		return countOf(
			cmds,
			[](const auto& c) -> auto
			{ return std::get_if<mocca::gfx::cmds::ConcatCmd>(&c) != nullptr; }
		);
	}

	inline auto firstConcat(const Commands& cmds)
		-> const mocca::gfx::cmds::ConcatCmd*
	{
		for (const auto& c : cmds)
		{
			if (const auto* concat =
					std::get_if<mocca::gfx::cmds::ConcatCmd>(&c))
			{
				return concat;
			}
		}
		return nullptr;
	}

	inline auto commandsOf(const mocca::Surface& s) -> Commands
	{
		return s.GetDrawData();
	}

	inline auto
	box(float w, float h, mocca::Color c = mocca::colors::Transparent)
		-> mocca::Element
	{
		return mocca::box(
			mocca::BoxDescriptor{
				.Style = {
					mocca::styles::Width(mocca::styles::px(w)),
					mocca::styles::Height(mocca::styles::px(h)),
					mocca::styles::BackgroundColor(c),
				},
			}
		);
	}

	inline auto boxWithText(float w, float h, std::string content)
		-> mocca::Element
	{
		return mocca::box(
			mocca::BoxDescriptor{
				.Style =
					{
						mocca::styles::Width(mocca::styles::px(w)),
						mocca::styles::Height(mocca::styles::px(h)),
					},
				.Children = {mocca::text(std::move(content))},
			}
		);
	}

	class FakeClock
	{
	public:
		explicit FakeClock(double frameMs = 16.0) : _frameMs(frameMs)
		{
		}

		[[nodiscard]] auto NowMs() const -> double
		{
			return _nowMs;
		}

		[[nodiscard]] auto Now() const -> double
		{
			return _nowMs / 1000.0;
		}

		[[nodiscard]] auto FrameMs() const -> double
		{
			return _frameMs;
		}

		auto SetFrameMs(double ms) -> void
		{
			_frameMs = ms;
		}

		auto AdvanceMs(double ms) -> double
		{
			_nowMs += ms;
			return ms / 1000.0;
		}

	private:
		double _frameMs;
		double _nowMs = 0.0;
	};

	class InputSequence
	{
	public:
		auto Move(float x, float y, mocca::Modifiers mods = {})
			-> InputSequence&
		{
			return _pointer(mocca::PointerEvent::Type::Move, x, y, 0, mods);
		}

		auto Down(float x, float y, int button = 0, mocca::Modifiers mods = {})
			-> InputSequence&
		{
			return _pointer(
				mocca::PointerEvent::Type::Down,
				x,
				y,
				button,
				mods
			);
		}

		auto Up(float x, float y, int button = 0, mocca::Modifiers mods = {})
			-> InputSequence&
		{
			return _pointer(mocca::PointerEvent::Type::Up, x, y, button, mods);
		}

		auto Click(float x, float y, int button = 0, mocca::Modifiers mods = {})
			-> InputSequence&
		{
			Down(x, y, button, mods);
			Up(x, y, button, mods);
			return *this;
		}

		auto Drag(
			float fromX,
			float fromY,
			float toX,
			float toY,
			int button = 0,
			int steps = 1
		) -> InputSequence&
		{
			Down(fromX, fromY, button);
			auto n = std::max(steps, 1);
			for (int i = 1; i <= n; ++i)
			{
				auto t = static_cast<float>(i) / static_cast<float>(n);
				Move(fromX + ((toX - fromX) * t), fromY + ((toY - fromY) * t));
			}
			Up(toX, toY, button);
			return *this;
		}

		auto Scroll(
			float x,
			float y,
			float scrollX,
			float scrollY,
			mocca::Modifiers mods = {}
		) -> InputSequence&
		{
			auto ev = mocca::PointerEvent{};
			ev.EventType = mocca::PointerEvent::Type::Scroll;
			ev.X = x;
			ev.Y = y;
			ev.ScrollX = scrollX;
			ev.ScrollY = scrollY;
			ev.Mods = mods;
			_batch.Pointer.push_back(ev);
			return *this;
		}

		auto Pointer(
			mocca::PointerEvent::Type type,
			float x,
			float y,
			std::uint32_t id = 0,
			mocca::PointerDevice device = mocca::PointerDevice::Mouse,
			int button = 0,
			bool primary = true
		) -> InputSequence&
		{
			auto ev = mocca::PointerEvent{};
			ev.EventType = type;
			ev.X = x;
			ev.Y = y;
			ev.Button = button;
			ev.PointerId = id;
			ev.Device = device;
			ev.IsPrimary = primary;
			_batch.Pointer.push_back(ev);
			return *this;
		}

		auto TouchDown(float x, float y, std::uint32_t id = 1) -> InputSequence&
		{
			return Pointer(
				mocca::PointerEvent::Type::Down,
				x,
				y,
				id,
				mocca::PointerDevice::Touch
			);
		}

		auto TouchMove(float x, float y, std::uint32_t id = 1) -> InputSequence&
		{
			return Pointer(
				mocca::PointerEvent::Type::Move,
				x,
				y,
				id,
				mocca::PointerDevice::Touch
			);
		}

		auto TouchUp(float x, float y, std::uint32_t id = 1) -> InputSequence&
		{
			return Pointer(
				mocca::PointerEvent::Type::Up,
				x,
				y,
				id,
				mocca::PointerDevice::Touch
			);
		}

		auto TouchCancel(float x, float y, std::uint32_t id = 1)
			-> InputSequence&
		{
			return Pointer(
				mocca::PointerEvent::Type::Cancel,
				x,
				y,
				id,
				mocca::PointerDevice::Touch
			);
		}

		auto Leave(float x = -1.0F, float y = -1.0F) -> InputSequence&
		{
			return _pointer(mocca::PointerEvent::Type::Leave, x, y, 0, {});
		}

		auto KeyDown(mocca::KeyCode code, mocca::Modifiers mods = {})
			-> InputSequence&
		{
			return _key(mocca::KeyEvent::Type::Down, code, mods);
		}

		auto KeyUp(mocca::KeyCode code, mocca::Modifiers mods = {})
			-> InputSequence&
		{
			return _key(mocca::KeyEvent::Type::Up, code, mods);
		}

		auto KeyRepeat(mocca::KeyCode code, mocca::Modifiers mods = {})
			-> InputSequence&
		{
			return _key(mocca::KeyEvent::Type::Repeat, code, mods);
		}

		auto Key(mocca::KeyCode code, mocca::Modifiers mods = {})
			-> InputSequence&
		{
			KeyDown(code, mods);
			KeyUp(code, mods);
			return *this;
		}

		auto Keys(std::initializer_list<mocca::KeyCode> codes) -> InputSequence&
		{
			for (auto code : codes)
			{
				Key(code);
			}
			return *this;
		}

		auto Text(std::string_view text) -> InputSequence&
		{
			auto ev = mocca::TextEvent{};
			ev.EventType = mocca::TextEvent::Type::Commit;
			ev.Text = std::string(text);
			_batch.Text.push_back(std::move(ev));
			return *this;
		}

		auto Type(std::string_view text) -> InputSequence&
		{
			for (char c : text)
			{
				Text(std::string_view(&c, 1));
			}
			return *this;
		}

		auto Preedit(
			std::string_view text,
			std::size_t begin = 0,
			std::size_t end = 0
		) -> InputSequence&
		{
			auto ev = mocca::TextEvent{};
			ev.EventType = mocca::TextEvent::Type::Preedit;
			ev.Text = std::string(text);
			ev.PreeditCursorBegin = begin;
			ev.PreeditCursorEnd = end;
			_batch.Text.push_back(std::move(ev));
			return *this;
		}

		auto Resize(float width, float height) -> InputSequence&
		{
			auto ev = mocca::SurfaceEvent{};
			ev.EventType = mocca::SurfaceEvent::Type::Resize;
			ev.Data1 = width;
			ev.Data2 = height;
			_batch.Surface.push_back(ev);
			return *this;
		}

		auto Close() -> InputSequence&
		{
			auto ev = mocca::SurfaceEvent{};
			ev.EventType = mocca::SurfaceEvent::Type::Close;
			_batch.Surface.push_back(ev);
			return *this;
		}

		auto FocusGained() -> InputSequence&
		{
			auto ev = mocca::SurfaceEvent{};
			ev.EventType = mocca::SurfaceEvent::Type::FocusGained;
			_batch.Surface.push_back(ev);
			return *this;
		}

		auto FocusLost() -> InputSequence&
		{
			auto ev = mocca::SurfaceEvent{};
			ev.EventType = mocca::SurfaceEvent::Type::FocusLost;
			_batch.Surface.push_back(ev);
			return *this;
		}

		auto Flush(mocca::Surface& surface) -> void
		{
			surface.ProcessInput(_batch);
			_batch.Clear();
		}

		[[nodiscard]] auto Batch() const -> const mocca::InputBatch&
		{
			return _batch;
		}

		[[nodiscard]] auto Empty() const -> bool
		{
			return _batch.Pointer.empty() && _batch.Pinch.empty() &&
				   _batch.Keyboard.empty() && _batch.Text.empty() &&
				   _batch.Surface.empty();
		}

		auto Clear() -> void
		{
			_batch.Clear();
		}

	private:
		auto _pointer(
			mocca::PointerEvent::Type type,
			float x,
			float y,
			int button,
			mocca::Modifiers mods
		) -> InputSequence&
		{
			auto ev = mocca::PointerEvent{};
			ev.EventType = type;
			ev.X = x;
			ev.Y = y;
			ev.Button = button;
			ev.Mods = mods;
			_batch.Pointer.push_back(ev);
			return *this;
		}

		auto _key(
			mocca::KeyEvent::Type type,
			mocca::KeyCode code,
			mocca::Modifiers mods
		) -> InputSequence&
		{
			auto ev = mocca::KeyEvent{};
			ev.EventType = type;
			ev.Code = code;
			ev.Mods = mods;
			_batch.Keyboard.push_back(ev);
			return *this;
		}

		mocca::InputBatch _batch;
	};

	inline auto send(mocca::Surface& surface, InputSequence& sequence) -> void
	{
		sequence.Flush(surface);
	}

	inline auto click(mocca::Surface& surface, float x, float y, int button = 0)
		-> void
	{
		InputSequence{}.Click(x, y, button).Flush(surface);
	}

	inline auto drag(
		mocca::Surface& surface,
		float fromX,
		float fromY,
		float toX,
		float toY,
		int button = 0,
		int steps = 1
	) -> void
	{
		InputSequence{}.Down(fromX, fromY, button).Flush(surface);

		auto n = std::max(steps, 1);
		for (int i = 1; i <= n; ++i)
		{
			auto t = static_cast<float>(i) / static_cast<float>(n);
			InputSequence{}
				.Move(fromX + ((toX - fromX) * t), fromY + ((toY - fromY) * t))
				.Flush(surface);
		}

		InputSequence{}.Up(toX, toY, button).Flush(surface);
	}

	inline auto pressKey(
		mocca::Surface& surface,
		mocca::KeyCode code,
		mocca::Modifiers mods = {}
	) -> void
	{
		InputSequence{}.Key(code, mods).Flush(surface);
	}

	inline auto typeText(mocca::Surface& surface, std::string_view text) -> void
	{
		InputSequence{}.Type(text).Flush(surface);
	}

	inline auto commitText(mocca::Surface& surface, std::string_view text)
		-> void
	{
		InputSequence{}.Text(text).Flush(surface);
	}

	inline auto snapshotOf(mocca::Surface& surface)
		-> std::shared_ptr<const mocca::aria::Snapshot>
	{
		return surface.BuildA11ySnapshot();
	}

	inline auto countRole(
		const mocca::aria::Snapshot& snapshot,
		mocca::aria::Role role
	) -> int
	{
		int n = 0;
		for (const auto& node : snapshot.Nodes)
		{
			if (node.Role == role)
			{
				n++;
			}
		}
		return n;
	}

	inline auto findRole(
		const mocca::aria::Snapshot& snapshot,
		mocca::aria::Role role
	) -> const mocca::aria::Node*
	{
		for (const auto& node : snapshot.Nodes)
		{
			if (node.Role == role)
			{
				return &node;
			}
		}
		return nullptr;
	}

	inline auto findAllOfRole(
		const mocca::aria::Snapshot& snapshot,
		mocca::aria::Role role
	) -> std::vector<const mocca::aria::Node*>
	{
		std::vector<const mocca::aria::Node*> nodes;
		for (const auto& node : snapshot.Nodes)
		{
			if (node.Role == role)
			{
				nodes.push_back(&node);
			}
		}
		return nodes;
	}

	inline auto findA11yNode(
		const mocca::aria::Snapshot& snapshot,
		mocca::detail::NodeId id
	) -> const mocca::aria::Node*
	{
		return snapshot.Find(id);
	}

	inline auto findA11yName(
		const mocca::aria::Snapshot& snapshot,
		std::string_view name
	) -> const mocca::aria::Node*
	{
		for (const auto& node : snapshot.Nodes)
		{
			if (node.Name == name)
			{
				return &node;
			}
		}
		return nullptr;
	}

	inline auto findA11yPropsId(
		const mocca::aria::Snapshot& snapshot,
		std::uint64_t id
	) -> const mocca::aria::Node*
	{
		for (const auto& node : snapshot.Nodes)
		{
			if (node.Props != nullptr && node.Props->Id == id)
			{
				return &node;
			}
		}
		return nullptr;
	}

	inline auto hasRole(
		const mocca::aria::Snapshot& snapshot,
		mocca::aria::Role role
	) -> bool
	{
		return findRole(snapshot, role) != nullptr;
	}

#define EXPECT_A11Y_ROLE(snapshot, role)                                       \
	EXPECT_NE(::mtest::findRole((snapshot), (role)), nullptr)

#define EXPECT_A11Y_ROLE_COUNT(snapshot, role, expected)                       \
	EXPECT_EQ(::mtest::countRole((snapshot), (role)), (expected))

	class RenderCounter
	{
	public:
		auto Bump() -> void
		{
			++_count;
		}

		[[nodiscard]] auto Count() const -> int
		{
			return _count;
		}

		[[nodiscard]] auto DeltaSince(int previous) const -> int
		{
			return _count - previous;
		}

		auto Reset() -> void
		{
			_count = 0;
		}

	private:
		int _count = 0;
	};

	template <class T> class ContextProbe
	{
	public:
		explicit ContextProbe(mocca::ContextKey<T> key) : _key(std::move(key))
		{
		}

		ContextProbe(std::string_view name, T fallback)
			: _key(name, std::move(fallback))
		{
		}

		auto Read() -> const T&
		{
			Renders.Bump();
			_value = mocca::useContext()->Get(_key);
			return *_value;
		}

		[[nodiscard]] auto Value() const -> const T&
		{
			return *_value;
		}

		[[nodiscard]] auto HasValue() const -> bool
		{
			return _value.has_value();
		}

		[[nodiscard]] auto ValueOr(const T& fallback) const -> const T&
		{
			return _value.has_value() ? *_value : fallback;
		}

		RenderCounter Renders;

	private:
		mocca::ContextKey<T> _key;
		std::optional<T> _value;
	};

	class AppTest : public ::testing::Test
	{
	public:
		explicit AppTest(const char* id = "mocca.test") : _app(id)
		{
		}

		[[nodiscard]] auto App() -> mocca::Application&
		{
			return _app;
		}

		[[nodiscard]] auto Clock() -> FakeClock&
		{
			return _clock;
		}

		[[nodiscard]] auto NowMs() const -> double
		{
			return _clock.NowMs();
		}

		auto SetFrameMs(double ms) -> void
		{
			_clock.SetFrameMs(ms);
		}

		auto Tick(int n = 1) -> void
		{
			for (int i = 0; i < n; ++i)
			{
				_app.Tick(_clock.AdvanceMs(16.0));
				_app.Render();
			}
		}

		auto Tick(double dt, int n = 1) -> void
		{
			for (int i = 0; i < n; ++i)
			{
				_app.Tick(_clock.AdvanceMs(dt * 1000.0));
				_app.Render();
			}
		}

		auto Step(int n = 1) -> void
		{
			for (int i = 0; i < n; ++i)
			{
				AdvanceMs(_clock.FrameMs());
			}
		}

		auto AdvanceMs(double ms) -> void
		{
			_app.Tick(_clock.AdvanceMs(ms));
			_app.Render();
		}

		auto Advance(double seconds) -> void
		{
			AdvanceMs(seconds * 1000.0);
		}

		template <class Predicate>
		auto RunUntil(Predicate&& predicate, int maxFrames = 120) -> bool
		{
			for (int i = 0; i < maxFrames; ++i)
			{
				if (predicate())
				{
					return true;
				}
				Step();
			}
			return predicate();
		}

	protected:
		void SetUp() override
		{
			mocca::Logger::SetLogCallback(
				[this](const mocca::LogMessage& m, void*) -> void
				{ _log.emplace_back(m.Message); }
			);
		}

		void TearDown() override
		{
			mocca::Logger::SetLogCallback(nullptr);
			_log.clear();
		}

		[[nodiscard]] auto Saw(std::string_view str) const -> bool
		{
			return std::ranges::any_of(
				_log,
				[str](const auto& m) -> auto
				{ return m.find(str) != std::string::npos; }
			);
		}

		[[nodiscard]] auto LogDump() const -> std::string
		{
			return _log.empty() ? "<nothing>" : _log.front();
		}

	private:
		mocca::Application _app;
		FakeClock _clock;
		std::vector<std::string> _log;
	};

	class SurfaceTest : public AppTest
	{
	public:
		explicit SurfaceTest(const char* id = "mocca.test.surface")
			: AppTest(id)
		{
		}

		auto AddSurface(mocca::SurfaceDesc desc, mocca::ComponentFn root)
			-> mocca::Surface*
		{
			desc.Root = std::move(root);
			return App().RegisterSurface(desc);
		}

		auto AddChildSurface(
			mocca::Surface* parent,
			mocca::SurfaceDesc desc,
			mocca::ComponentFn root,
			mocca::detail::NodeId anchor = 0
		) -> mocca::Surface*
		{
			desc.Parent = parent;
			desc.Context.Parent = parent;
			desc.Context.Anchor = anchor;
			return AddSurface(std::move(desc), std::move(root));
		}
	};

	class DeathWatch
	{
	public:
		void Watch(mocca::Surface* s)
		{
			_doomed = s;
		}

		[[nodiscard]] auto Count() const -> int
		{
			return _count;
		}

		auto Note(void* data) -> void
		{
			if (data == static_cast<void*>(_doomed))
			{
				_count++;
			}
		}

	private:
		mocca::Surface* _doomed = nullptr;
		int _count = 0;
	};

	class LifecycleTestBase : public AppTest
	{
	public:
		explicit LifecycleTestBase(const char* id = "mocca.test.lifecycle")
			: AppTest(id)
		{
			App().On(
				mocca::ApplicationEvent::SurfaceDestroyed,
				[this](void* d, void*) -> bool
				{
					Watch.Note(d);
					return true;
				}
			);
		}

		DeathWatch Watch;
	};

	inline auto makeParentChildTree(
		AppTest& t,
		mocca::Surface** outParent = nullptr,
		mocca::Surface** outChild = nullptr
	) -> std::pair<mocca::Surface*, mocca::Surface*>
	{
		auto* parent = t.App().RegisterSurface({
			.Width = 200,
			.Height = 200,
			.Title = "parent",
			.Root = []() -> mocca::Element
			{ return box(200, 200, mocca::colors::Black); },
		});

		auto* child = t.App().RegisterSurface({
			.Width = 50,
			.Height = 50,
			.Title = "child",
			.Parent = parent,
			.Root = []() -> mocca::Element
			{ return box(50, 50, mocca::colors::Blue); },
		});

		if (outParent != nullptr)
		{
			*outParent = parent;
		}
		if (outChild != nullptr)
		{
			*outChild = child;
		}

		return {parent, child};
	}
}