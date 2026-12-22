#include "TestSupport.h"
#include "text/Unicode.h"
#include <filesystem>
#include <fstream>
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
					if (line.empty() || line.front() == '#')
					{
						continue;
					}

					auto columns = Split(line, '\t');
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
			std::string Error;
		};

		auto GoldenPath() -> std::string
		{
			if (mc_editableGolden[0] != '\0')
			{
				return mc_editableGolden;
			}

			return std::filesystem::current_path() /
				   "test/parity/editable-golden.tsv";
		}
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

		static auto SkipReason() -> std::string
		{
			return "no golden table at " + GoldenPath() +
				   " (run: node tools/input/run.mjs --update)";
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

		EXPECT_TRUE(golden.Error.empty()) << golden.Error;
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

	TEST_F(EditableParityTest, ReplaysAgainstWidget)
	{
		const auto& golden = Load();
		if (!Ready())
		{
			GTEST_SKIP() << SkipReason();
		}

		GTEST_SKIP() << "there's no widget yet duh";
	}
}
