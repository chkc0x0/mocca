#include "TestSupport.h"
#include "behaviors/Editable.h"
#include "core/Hooks.h"
#include "core/NodeRef.h"
#include "style/StyleEnums.h"
#include "widgets/InputBase.h"
#include "text/Unicode.h"
#include <filesystem>
#include <fstream>
#include <unordered_map>
#include <optional>
#include <string>
#include <vector>

#ifndef mc_editableGolden
#	define mc_editableGolden ""
#endif

namespace mtest
{
	namespace
	{
		auto Unescape(std::string_view in) -> std::string
		{
			std::string out;
			out.reserve(in.size());

			for (std::size_t i = 0; i < in.size(); ++i)
			{
				if (in[i] != '\\' || i + 1 >= in.size())
				{
					out.push_back(in[i]);
					continue;
				}

				switch (in[++i])
				{
				case 't':
					out.push_back('\t');
					break;
				case 'n':
					out.push_back('\n');
					break;
				case 'r':
					out.push_back('\r');
					break;
				case '\\':
					out.push_back('\\');
					break;
				default:
					out.push_back(in[i]);
					break;
				}
			}

			return out;
		}

		auto ParseQuoted(std::string_view in) -> std::optional<std::string>
		{
			if (in.size() < 2 || in.front() != '"' || in.back() != '"')
			{
				return std::nullopt;
			}

			return Unescape(in.substr(1, in.size() - 2));
		}

		auto Split(std::string_view line, char sep) -> std::vector<std::string>
		{
			std::vector<std::string> out;
			std::size_t start = 0;

			while (true)
			{
				auto at = line.find(sep, start);
				if (at == std::string_view::npos)
				{
					out.emplace_back(line.substr(start));
					return out;
				}

				out.emplace_back(line.substr(start, at - start));
				start = at + 1;
			}
		}

		struct FieldConfig
		{
			bool Multiline = false;
			bool Password = false;
			bool ReadOnly = false;
			bool Disabled = false;
			int MaxLength = -1;
		};

		struct GoldenRow
		{
			std::string Case;
			int Step = 0;
			std::string Action;
			std::string Payload;
			std::string Value;
			int SelStart = 0;
			int SelEnd = 0;
			std::string Direction;
			bool Focused = false;
			std::string Events;
			int Line = 0;
		};

		class Golden
		{
		public:
			[[nodiscard]] auto Load(const std::string& path) -> bool
			{
				std::ifstream file(path);
				if (!file)
				{
					return false;
				}

				std::string line;
				int number = 0;

				while (std::getline(file, line))
				{
					++number;
					if (line.empty())
					{
						continue;
					}
					if (!line.starts_with("#field\t") && line.front() == '#')
					{
						continue;
					}

					auto columns = Split(line, '\t');
					if (columns.size() == 9 && columns[0] == "#field")
					{
						FieldConfig config;
						for (std::size_t i = 2; i < 7; ++i)
						{
							const auto& value = columns[i];
							if (value.starts_with("tag="))
							{
								config.Multiline = value.substr(4) ==
												   "textarea";
							}
							else if (value.starts_with("type="))
							{
								auto kind = value.substr(5);
								config.Password = kind == "password";
							}
							else if (value.starts_with("maxlength="))
							{
								config.MaxLength = std::stoi(value.substr(10));
							}
							else if (value.starts_with("readonly="))
							{
								config.ReadOnly = value.substr(9) == "1";
							}
							else if (value.starts_with("disabled="))
							{
								config.Disabled = value.substr(9) == "1";
							}
						}
						Fields[columns[1]] = config;
						continue;
					}

					if (columns.size() != 9)
					{
						Error = "line " + std::to_string(number) + " has " +
								std::to_string(columns.size()) + " columns";
						return false;
					}

					auto value = ParseQuoted(columns[4]);
					if (!value.has_value())
					{
						Error = "line " + std::to_string(number) +
								" has an unquoted value";
						return false;
					}

					auto sel = Split(columns[5], ',');
					if (sel.size() != 2)
					{
						Error = "line " + std::to_string(number) +
								" has a malformed selection";
						return false;
					}

					Rows.push_back(
						GoldenRow{
							.Case = columns[0],
							.Step = std::stoi(columns[1]),
							.Action = columns[2],
							.Payload = columns[3],
							.Value = *value,
							.SelStart = std::stoi(sel[0]),
							.SelEnd = std::stoi(sel[1]),
							.Direction = columns[6],
							.Focused = columns[7] == "1",
							.Events = columns[8],
							.Line = number,
						}
					);
				}

				return true;
			}

			[[nodiscard]] auto Cases() const -> std::vector<std::string>
			{
				std::vector<std::string> names;
				for (const auto& row : Rows)
				{
					if (names.empty() || names.back() != row.Case)
					{
						names.push_back(row.Case);
					}
				}
				return names;
			}

			std::vector<GoldenRow> Rows;
			std::unordered_map<std::string, FieldConfig> Fields;
			std::string Error;
		};

		auto GoldenPath() -> std::string
		{
			if (mc_editableGolden[0] != '\0')
			{
				return mc_editableGolden;
			}

			return std::filesystem::current_path() /
				   "test/data/input-golden.tsv";
		}
	}

	struct KnownDivergence
	{
		const char* Case;
		int Step;
		const char* Why;
	};

	inline constexpr KnownDivergence KnownDivergences[] = {
		{
			.Case = "caret.verticalKeepsLine",
			.Step = 3,
			.Why = "Up/Down keep preferred column measured in pixels, "
				   "font is not chrome's",
		},
		{
			.Case = "caret.verticalKeepsLine",
			.Step = 4,
			.Why = "same as caret.verticalKeepsLine",
		},
		{
			.Case = "undo.coalescing",
			.Step = 5,
			.Why = "chrome treats each synthetic insert text as its own undo "
				   "group",
		},
		{
			.Case = "undo.afterPaste",
			.Step = 4,
			.Why = "same as undo.coalescing",
		},
	};

	auto isKnownDivergence(const std::string& name, int step) -> const char*
	{
		for (const auto& known : KnownDivergences)
		{
			if (name == known.Case && step == known.Step)
			{
				return known.Why;
			}
		}
		return nullptr;
	}

	class EditableParityTest : public SurfaceTest
	{
	public:
		EditableParityTest() : SurfaceTest("mocca.test.parity")
		{
		}

	protected:
		auto Load() -> const Golden&
		{
			if (!_loaded)
			{
				_loaded = true;
				_ok = _golden.Load(GoldenPath());
			}
			return _golden;
		}

		auto Ready() const -> bool
		{
			return _ok;
		}

		auto SkipReason() const -> std::string
		{
			return "no golden table at " + GoldenPath() + " (" + _golden.Error +
				   ")" + " (run: node tools/input/run.mjs --update)";
		}

	private:
		Golden _golden;
		bool _loaded = false;
		bool _ok = false;
	};

	TEST_F(EditableParityTest, TableParses)
	{
		const auto& golden = Load();
		if (!Ready())
		{
			GTEST_SKIP() << SkipReason();
		}

		if (!golden.Error.empty())
		{
			ADD_FAILURE() << "parse error: " << golden.Error;
		}
		EXPECT_GT(golden.Rows.size(), 100U);
		EXPECT_GE(golden.Cases().size(), 30U);
	}

	TEST_F(EditableParityTest, SelectionIndicesInsideValue)
	{
		const auto& golden = Load();
		if (!Ready())
		{
			GTEST_SKIP() << SkipReason();
		}

		for (const auto& row : golden.Rows)
		{
			auto graphemes = mocca::mtext::Unicode::CountGraphemes(row.Value);

			EXPECT_GE(row.SelStart, 0) << row.Case << " line " << row.Line;
			EXPECT_LE(row.SelEnd, static_cast<int>(graphemes))
				<< row.Case << " step " << row.Step << ": selection "
				<< row.SelStart << "," << row.SelEnd << " past the end of \""
				<< row.Value << "\"";
			EXPECT_LE(row.SelStart, row.SelEnd)
				<< row.Case << " step " << row.Step;
		}
	}

	TEST_F(EditableParityTest, StepsContiguousPerCase)
	{
		const auto& golden = Load();
		if (!Ready())
		{
			GTEST_SKIP() << SkipReason();
		}

		std::string current;
		int expected = 0;

		for (const auto& row : golden.Rows)
		{
			if (row.Case != current)
			{
				current = row.Case;
				expected = 0;
			}

			EXPECT_EQ(row.Step, expected)
				<< row.Case << " line " << row.Line << " skips a step";
			expected = row.Step + 1;
		}
	}

	using namespace mocca::behaviors;

	auto chromeName(input::InputType type) -> const char*
	{
		switch (type)
		{
		case input::InputType::InsertText:
			return "insertText";
		case input::InputType::InsertLineBreak:
			return "insertLineBreak";
		case input::InputType::InsertFromPaste:
			return "insertFromPaste";
		case input::InputType::DeleteContentBackward:
			return "deleteContentBackward";
		case input::InputType::DeleteContentForward:
			return "deleteContentForward";
		case input::InputType::DeleteWordBackward:
			return "deleteWordBackward";
		case input::InputType::DeleteWordForward:
			return "deleteWordForward";
		case input::InputType::DeleteByCut:
			return "deleteByCut";
		case input::InputType::InsertCompositionText:
			return "insertCompositionText";
		case input::InputType::DeleteCompositionText:
			return "deleteCompositionText";
		case input::InputType::HistoryUndo:
			return "historyUndo";
		case input::InputType::HistoryRedo:
			return "historyRedo";
		}
		return "?";
	}

	auto keyOf(const std::string& name) -> mocca::KeyCode
	{
		if (name == "ArrowLeft")
		{
			return mocca::KeyCode::Left;
		}
		if (name == "ArrowRight")
		{
			return mocca::KeyCode::Right;
		}
		if (name == "ArrowUp")
		{
			return mocca::KeyCode::Up;
		}
		if (name == "ArrowDown")
		{
			return mocca::KeyCode::Down;
		}
		if (name == "Home")
		{
			return mocca::KeyCode::Home;
		}
		if (name == "End")
		{
			return mocca::KeyCode::End;
		}
		if (name == "PageUp")
		{
			return mocca::KeyCode::PageUp;
		}
		if (name == "PageDown")
		{
			return mocca::KeyCode::PageDown;
		}
		if (name == "Backspace")
		{
			return mocca::KeyCode::Backspace;
		}
		if (name == "Delete")
		{
			return mocca::KeyCode::Delete;
		}
		if (name == "Enter")
		{
			return mocca::KeyCode::Enter;
		}
		if (name == "Tab")
		{
			return mocca::KeyCode::Tab;
		}
		if (name == "Escape")
		{
			return mocca::KeyCode::Escape;
		}
		if (name == "Insert")
		{
			return mocca::KeyCode::Insert;
		}
		if (name.size() == 1)
		{
			return static_cast<mocca::KeyCode>(
				static_cast<int>(mocca::KeyCode::A) +
				(name[0] >= 'a' ? name[0] - 'a' : -1)
			);
		}
		return mocca::KeyCode::Unknown;
	}

	auto byteOf(const std::string& text, int grapheme) -> uint32_t
	{
		uint32_t cursor = 0;
		for (int i = 0; i < grapheme; ++i)
		{
			cursor = mocca::mtext::Unicode::NextGraphemeBoundary(text, cursor);
		}
		return cursor;
	}

	auto graphemeOf(const std::string& text, uint32_t byte) -> int
	{
		int count = 0;
		uint32_t cursor = 0;
		while (cursor < byte && cursor < text.size())
		{
			cursor = mocca::mtext::Unicode::NextGraphemeBoundary(text, cursor);
			count++;
		}
		return count;
	}

	struct Replay
	{
		input::EditableController Controller;
		mocca::NodeRef Host;
		std::vector<std::string> Log;
		std::vector<std::string> Veto;
	};

	struct CaseState
	{
		input::EditableController Controller;
		mocca::NodeRef Host;
		std::vector<std::string> Log;
		std::vector<std::string> Veto;

		[[nodiscard]] auto Logged() const -> std::string
		{
			if (Log.empty())
			{
				return "-";
			}

			std::string joined;
			for (const auto& entry : Log)
			{
				if (!joined.empty())
				{
					joined.push_back(',');
				}
				joined += entry;
			}
			return joined;
		}
	};

	auto unquote(const std::string& payload) -> std::string
	{
		if (payload.size() < 2 || payload.front() != '"')
		{
			return payload;
		}

		std::string out;
		for (std::size_t i = 1; i + 1 < payload.size(); ++i)
		{
			if (payload[i] == '\\' && i + 2 < payload.size())
			{
				switch (payload[++i])
				{
				case 't':
					out.push_back('\t');
					break;
				case 'n':
					out.push_back('\n');
					break;
				case 'r':
					out.push_back('\r');
					break;
				case '\\':
					out.push_back('\\');
					break;
				default:
					out.push_back(payload[i]);
					break;
				}
				continue;
			}

			out.push_back(payload[i]);
		}

		return out;
	}

	TEST_F(EditableParityTest, ReplaysAgainstWidget)
	{
		const auto& golden = Load();
		if (!Ready())
		{
			GTEST_SKIP() << SkipReason();
		}

		struct Report
		{
			int Checked = 0;
			int Failed = 0;
			int Known = 0;
			std::string Text;
		} report;

		std::string currentCase;
		std::shared_ptr<CaseState> state;
		mocca::Surface* surface = nullptr;

		for (const auto& row : golden.Rows)
		{
			if (row.Case != currentCase)
			{
				currentCase = row.Case;
				state = std::make_shared<CaseState>();
				surface = nullptr;
			}

			if (surface == nullptr)
			{
				auto initial = row.Step == 0 ? row.Value : std::string{};
				const auto& caseState = state;
				FieldConfig config;
				if (auto it = golden.Fields.find(row.Case);
					it != golden.Fields.end())
				{
					config = it->second;
				}

				surface = AddSurface(
					{.Width = 400, .Height = 240, .Title = "parity"},
					[caseState, initial, config]() -> mocca::Element
					{
						using namespace mocca::styles;
						return mocca::widgets::InputBase({
							.Ref = &caseState->Host,
							.Style =
								{
									Width(px(240)),
									Height(px(config.Multiline ? 160 : 40)),
								},
							.DefaultValue = initial,
							.Events =
								{
									mocca::on(
										mocca::behaviors::input::events::
											BeforeInput,
										[caseState](
											mocca::behaviors::input::
												BeforeInputEvent& ev
										) -> void
										{
											auto name = std::string(
												chromeName(ev.Type)
											);
											caseState->Log.push_back(
												"beforeinput:" + name +
												(ev.Cancelable ? "" : "~")
											);
											for (const auto& veto :
												 caseState->Veto)
											{
												if (veto == name)
												{
													ev.Details.Cancel();
												}
											}
										}
									),
									mocca::on(
										mocca::behaviors::input::events::Input,
										[caseState](
											mocca::behaviors::input::InputEvent&
												ev
										) -> void
										{
											caseState->Log.push_back(
												"input:" +
												std::string(chromeName(ev.Type))
											);
										}
									),
								},
							.ReadOnly = config.ReadOnly,
							.Disabled = config.Disabled,
							.Multiline = config.Multiline,
							.Obscure = config.Password
										   ? mocca::mtext::ObscureMode::Password
										   : mocca::mtext::ObscureMode::None,
							.MaxGraphemes = config.MaxLength,
							.Controller = caseState->Controller,
						});
					}
				);
			}

			Tick(2);
			state->Log.clear();

			if (row.Action == "focus")
			{
				state->Host.Focus(mocca::FocusReason::Pointer);
			}
			else if (row.Action == "blur")
			{
				state->Host.Blur();
			}
			else if (row.Action == "focusBody")
			{
				surface->ClearFocus();
			}
			else if (row.Action == "key")
			{
				auto plus = row.Payload.find('@');
				auto name = row.Payload.substr(0, plus);
				mocca::Modifiers mods{};

				if (plus != std::string::npos)
				{
					auto list = row.Payload.substr(plus + 1);
					mods.Ctrl = list.contains("ctrl");
					mods.Shift = list.contains("shift");
					mods.Alt = list.contains("alt");
					mods.Meta = list.contains("meta");
				}

				if (name == "Tab")
				{
					state->Host.Focus(mocca::FocusReason::Keyboard);
				}
				else
				{
					pressKey(*surface, keyOf(name), mods);
				}
			}
			else if (row.Action == "text" || row.Action == "type")
			{
				auto text = unquote(row.Payload);
				if (row.Action == "text")
				{
					commitText(*surface, text);
				}
				else
				{
					typeText(*surface, text);
				}
			}
			else if (row.Action == "select")
			{
				auto comma = row.Payload.find(',');
				auto a = std::stoi(row.Payload.substr(0, comma));
				auto b = std::stoi(row.Payload.substr(comma + 1));
				auto display = state->Controller.Display();
				state->Controller.SetSelection(
					byteOf(display, a),
					byteOf(display, b)
				);
			}
			else if (row.Action == "click")
			{
				auto at = row.Payload;
				auto count = 1;
				if (auto x = at.find('x'); x != std::string::npos)
				{
					count = std::stoi(at.substr(x + 1));
					at = at.substr(0, x);
				}
				bool shift = at.contains("@shift");
				if (shift)
				{
					at = at.substr(0, at.find('@'));
				}

				auto offset = std::stoi(at);
				auto rect = state->Controller.CaretRectAt(
					byteOf(state->Controller.Display(), offset)
				);
				auto host = state->Host.Rect();

				auto x = offset > 0 ? rect.X - 1.0F : rect.X + 1.0F;
				x = std::clamp(x, host.X + 1.0F, host.X + host.Width - 1.0F);
				auto y = std::clamp(
					rect.Y + (0.5F * rect.Height),
					host.Y + 1.0F,
					host.Y + host.Height - 1.0F
				);

				auto mods = mocca::Modifiers{.Shift = shift};
				for (int i = 0; i < count; ++i)
				{
					InputSequence{}
						.Down(x, y, 0, mods)
						.Up(x, y, 0, mods)
						.Flush(*surface);
				}
			}
			else if (row.Action == "clickFar")
			{
				auto host = state->Host.Rect();
				click(
					*surface,
					host.X + host.Width - 12.0F,
					host.Y + (host.Height * 0.5F)
				);
			}
			else if (row.Action == "drag")
			{
				auto arrow = row.Payload.find("->");
				auto from = std::stoi(row.Payload.substr(0, arrow));
				auto to = std::stoi(row.Payload.substr(arrow + 2));
				auto display = state->Controller.Display();
				auto a = state->Controller.CaretRectAt(byteOf(display, from));
				auto b = state->Controller.CaretRectAt(byteOf(display, to));
				drag(
					*surface,
					a.X - 1.0F,
					a.Y + (a.Height * 0.5F),
					b.X - 1.0F,
					b.Y + (b.Height * 0.5F),
					0,
					4
				);
			}
			else if (row.Action == "compose")
			{
				auto text = unquote(row.Payload);
				InputSequence{}
					.Preedit(text, text.size(), text.size())
					.Flush(*surface);
			}
			else if (row.Action == "setClipboard")
			{
				mocca::Surface::SetClipboardText(unquote(row.Payload));
			}
			else if (row.Action == "veto")
			{
				state->Veto.clear();
				if (row.Payload != "none")
				{
					std::string list = row.Payload;
					std::size_t start = 0;
					while (true)
					{
						auto plus = list.find('+', start);
						state->Veto.push_back(list.substr(
							start,
							plus == std::string::npos ? std::string::npos
													  : plus - start
						));
						if (plus == std::string::npos)
						{
							break;
						}
						start = plus + 1;
					}
				}
			}

			Tick(2);

			bool password = false;
			if (auto it = golden.Fields.find(row.Case);
				it != golden.Fields.end())
			{
				password = it->second.Password;
			}

			bool composing = state->Controller.IsComposing();
			auto shown = password ? state->Controller.Value()
								  : state->Controller.Display();
			auto selection = state->Controller.DisplaySelection();
			if (composing)
			{
				auto caret = state->Controller.DisplayCaret();
				selection = {caret, caret};
			}

			const auto& actualValue = shown;
			auto actualStart = graphemeOf(shown, selection.first);
			auto actualEnd = graphemeOf(shown, selection.second);
			auto actualFocus = state->Host.IsFocused();
			auto actualEvents = state->Logged();

			bool ok = actualValue == row.Value && actualStart == row.SelStart &&
					  actualEnd == row.SelEnd && actualFocus == row.Focused &&
					  actualEvents == row.Events;

			++report.Checked;
			if (ok)
			{
				if (isKnownDivergence(row.Case, row.Step) != nullptr)
				{
					ADD_FAILURE() << row.Case << " step " << row.Step
								  << " now matches chrome; delete entry from "
									 "KnownDivergences";
				}
				continue;
			}

			auto escaped = [](const std::string& text) -> std::string
			{
				std::string out;
				for (char c : text)
				{
					if (c == '\n')
					{
						out += "\\n";
					}
					else if (c == '\t')
					{
						out += "\\t";
					}
					else
					{
						out.push_back(c);
					}
				}
				return out;
			};

			if (isKnownDivergence(row.Case, row.Step) != nullptr)
			{
				++report.Known;
				continue;
			}

			++report.Failed;
			if (report.Failed <= 14)
			{
				report.Text += "  " + row.Case + " step " +
							   std::to_string(row.Step) + " (" + row.Action +
							   " " + row.Payload + ")\n";
				report.Text += "    want value " + escaped(row.Value) +
							   " sel " + std::to_string(row.SelStart) + "," +
							   std::to_string(row.SelEnd) + " focus " +
							   (row.Focused ? "1" : "0") + " events " +
							   row.Events + "\n";
				report.Text += "    got  value " + escaped(actualValue) +
							   " sel " + std::to_string(actualStart) + "," +
							   std::to_string(actualEnd) + " focus " +
							   (actualFocus ? "1" : "0") + " events " +
							   actualEvents + "\n";
			}
		}

		EXPECT_EQ(report.Known, 4)
			<< "the divergence list is stale: " << report.Known
			<< " of the four known divergences still diverge";

		EXPECT_EQ(report.Failed, 0) << report.Failed << " of " << report.Checked
									<< " steps diverge from Chrome:\n"
									<< report.Text;
	}
}
