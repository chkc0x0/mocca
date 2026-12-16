#include "gfx/Path.h"
#include <charconv>
#include <system_error>

namespace mocca::gfx
{
	auto isWsp(char c) -> bool
	{
		return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f';
	}

	auto isDigit(char c) -> bool
	{
		return c >= '0' && c <= '9';
	}

	auto isNumberStart(char c) -> bool
	{
		return isDigit(c) || c == '+' || c == '-' || c == '.';
	}

	auto isCommand(char c) -> bool
	{
		switch (c)
		{
		case 'M':
		case 'm':
		case 'L':
		case 'l':
		case 'H':
		case 'h':
		case 'V':
		case 'v':
		case 'C':
		case 'c':
		case 'S':
		case 's':
		case 'Q':
		case 'q':
		case 'T':
		case 't':
		case 'A':
		case 'a':
		case 'Z':
		case 'z':
			return true;
		default:
			return false;
		}
	}

	auto isCubicCommand(char c) -> bool
	{
		return c == 'C' || c == 'c' || c == 'S' || c == 's';
	}

	auto isQuadCommand(char c) -> bool
	{
		return c == 'Q' || c == 'q' || c == 'T' || c == 't';
	}

	struct Scanner
	{
	public:
		std::string_view Text;
		std::size_t Pos = 0;

		[[nodiscard]] auto AtEnd() const -> bool
		{
			return Pos >= Text.size();
		}

		[[nodiscard]] auto NumberAhead() const -> bool
		{
			return !AtEnd() && isNumberStart(Text[Pos]);
		}

		void SkipWsp()
		{
			while (!AtEnd() && isWsp(Text[Pos]))
			{
				++Pos;
			}
		}

		void SkipCommaWsp()
		{
			SkipWsp();
			if (!AtEnd() && Text[Pos] == ',')
			{
				++Pos;
				SkipWsp();
			}
		}

		auto ReadNumber(float& value) -> bool
		{
			SkipCommaWsp();

			std::size_t start = Pos;
			std::size_t size = Text.size();

			if (Pos < size && (Text[Pos] == '+' || Text[Pos] == '-'))
			{
				++Pos;
			}

			bool digits = false;
			while (Pos < size && isDigit(Text[Pos]))
			{
				++Pos;
				digits = true;
			}

			if (Pos < size && Text[Pos] == '.')
			{
				++Pos;
				while (Pos < size && isDigit(Text[Pos]))
				{
					++Pos;
					digits = true;
				}
			}

			if (!digits)
			{
				Pos = start;
				return false;
			}

			if (Pos < size && (Text[Pos] == 'e' || Text[Pos] == 'E'))
			{
				std::size_t exponent = Pos;
				++Pos;
				if (Pos < size && (Text[Pos] == '+' || Text[Pos] == '-'))
				{
					++Pos;
				}
				if (Pos < size && isDigit(Text[Pos]))
				{
					while (Pos < size && isDigit(Text[Pos]))
					{
						++Pos;
					}
				}
				else
				{
					Pos = exponent;
				}
			}

			float parsed = 0.0F;
			auto result =
				std::from_chars(Text.data() + start, Text.data() + Pos, parsed);

			if (result.ec != std::errc{} || result.ptr != Text.data() + Pos)
			{
				Pos = start;
				return false;
			}

			value = parsed;
			return true;
		}

		auto ReadFlag(bool& value) -> bool
		{
			SkipCommaWsp();
			if (AtEnd() || (Text[Pos] != '0' && Text[Pos] != '1'))
			{
				return false;
			}

			value = Text[Pos] == '1';
			++Pos;
			return true;
		}
	};

	auto Path::ParsePathData(std::string_view data, Path& out)
		-> ParseError
	{
		std::size_t previous = out.Segments().size();
		Scanner scanner{.Text = data};

		scanner.SkipWsp();
		if (scanner.AtEnd())
		{
			return {};
		}

		Vector2 current{};
		Vector2 subpathStart{};
		Vector2 lastCubicControl{};
		Vector2 lastQuadControl{};
		bool haveSubpath = false;
		char lastCommand = '\0';

		auto fail = [&out, previous](
						std::size_t offset,
						std::string_view message
					) -> ParseError
		{
			out.Truncate(previous);
			return ParseError{.Ok = false, .Offset = offset, .Message = message};
		};

		while (!scanner.AtEnd())
		{
			scanner.SkipWsp();
			if (scanner.AtEnd())
			{
				break;
			}

			std::size_t commandOffset = scanner.Pos;
			char command = scanner.Text[scanner.Pos];

			if (!isCommand(command))
			{
				return fail(commandOffset, "expected a path command");
			}

			if (!haveSubpath && command != 'M' && command != 'm')
			{
				return fail(
					commandOffset,
					"path data must begin with a moveto"
				);
			}

			++scanner.Pos;

			if (command == 'Z' || command == 'z')
			{
				out.Close();
				current = subpathStart;
				lastCommand = command;
				continue;
			}

			bool first = true;

			while (true)
			{
				scanner.SkipCommaWsp();
				if (!scanner.NumberAhead())
				{
					break;
				}

				if (command == 'M' || command == 'm')
				{
					float x = 0.0F;
					float y = 0.0F;
					if (!scanner.ReadNumber(x) || !scanner.ReadNumber(y))
					{
						return fail(scanner.Pos, "expected a number");
					}

					bool relative = command == 'm';
					Vector2 point = relative
											  ? Vector2{
													.X = current.X + x,
													.Y = current.Y + y,
												}
											  : Vector2{.X = x, .Y = y};

					if (first)
					{
						out.MoveTo(point.X, point.Y);
						subpathStart = point;
						haveSubpath = true;
					}
					else
					{
						out.LineTo(point.X, point.Y);
					}

					current = point;
					lastCommand = command;
					command = relative ? 'l' : 'L';
				}
				else if (command == 'L' || command == 'l')
				{
					float x = 0.0F;
					float y = 0.0F;
					if (!scanner.ReadNumber(x) || !scanner.ReadNumber(y))
					{
						return fail(scanner.Pos, "expected a number");
					}

					bool relative = command == 'l';
					Vector2 point = relative
											  ? Vector2{
													.X = current.X + x,
													.Y = current.Y + y,
												}
											  : Vector2{.X = x, .Y = y};

					out.LineTo(point.X, point.Y);
					current = point;
					lastCommand = command;
				}
				else if (command == 'H' || command == 'h')
				{
					float x = 0.0F;
					if (!scanner.ReadNumber(x))
					{
						return fail(scanner.Pos, "expected a number");
					}

					bool relative = command == 'h';
					float target = relative ? current.X + x : x;

					out.LineTo(target, current.Y);
					current.X = target;
					lastCommand = command;
				}
				else if (command == 'V' || command == 'v')
				{
					float y = 0.0F;
					if (!scanner.ReadNumber(y))
					{
						return fail(scanner.Pos, "expected a number");
					}

					bool relative = command == 'v';
					float target = relative ? current.Y + y : y;

					out.LineTo(current.X, target);
					current.Y = target;
					lastCommand = command;
				}
				else if (command == 'C' || command == 'c')
				{
					float c1x = 0.0F;
					float c1y = 0.0F;
					float c2x = 0.0F;
					float c2y = 0.0F;
					float x = 0.0F;
					float y = 0.0F;

					if (!scanner.ReadNumber(c1x) || !scanner.ReadNumber(c1y) ||
						!scanner.ReadNumber(c2x) || !scanner.ReadNumber(c2y) ||
						!scanner.ReadNumber(x) || !scanner.ReadNumber(y))
					{
						return fail(scanner.Pos, "expected a number");
					}

					bool relative = command == 'c';
					if (relative)
					{
						c1x += current.X;
						c1y += current.Y;
						c2x += current.X;
						c2y += current.Y;
						x += current.X;
						y += current.Y;
					}

					out.CubicTo(c1x, c1y, c2x, c2y, x, y);
					lastCubicControl = {.X = c2x, .Y = c2y};
					current = {.X = x, .Y = y};
					lastCommand = command;
				}
				else if (command == 'S' || command == 's')
				{
					float c2x = 0.0F;
					float c2y = 0.0F;
					float x = 0.0F;
					float y = 0.0F;

					if (!scanner.ReadNumber(c2x) || !scanner.ReadNumber(c2y) ||
						!scanner.ReadNumber(x) || !scanner.ReadNumber(y))
					{
						return fail(scanner.Pos, "expected a number");
					}

					bool relative = command == 's';
					if (relative)
					{
						c2x += current.X;
						c2y += current.Y;
						x += current.X;
						y += current.Y;
					}

					Vector2 c1 =
						isCubicCommand(lastCommand)
							? Vector2{
								  .X = (2.0F * current.X) - lastCubicControl.X,
								  .Y = (2.0F * current.Y) -
									   lastCubicControl.Y,
							  }
							: current;

					out.CubicTo(c1.X, c1.Y, c2x, c2y, x, y);
					lastCubicControl = {.X = c2x, .Y = c2y};
					current = {.X = x, .Y = y};
					lastCommand = command;
				}
				else if (command == 'Q' || command == 'q')
				{
					float cx = 0.0F;
					float cy = 0.0F;
					float x = 0.0F;
					float y = 0.0F;

					if (!scanner.ReadNumber(cx) || !scanner.ReadNumber(cy) ||
						!scanner.ReadNumber(x) || !scanner.ReadNumber(y))
					{
						return fail(scanner.Pos, "expected a number");
					}

					bool relative = command == 'q';
					if (relative)
					{
						cx += current.X;
						cy += current.Y;
						x += current.X;
						y += current.Y;
					}

					out.QuadTo(cx, cy, x, y);
					lastQuadControl = {.X = cx, .Y = cy};
					current = {.X = x, .Y = y};
					lastCommand = command;
				}
				else if (command == 'T' || command == 't')
				{
					float x = 0.0F;
					float y = 0.0F;

					if (!scanner.ReadNumber(x) || !scanner.ReadNumber(y))
					{
						return fail(scanner.Pos, "expected a number");
					}

					bool relative = command == 't';
					if (relative)
					{
						x += current.X;
						y += current.Y;
					}

					Vector2 control =
						isQuadCommand(lastCommand)
							? Vector2{
								  .X = (2.0F * current.X) - lastQuadControl.X,
								  .Y = (2.0F * current.Y) -
									   lastQuadControl.Y,
							  }
							: current;

					out.QuadTo(control.X, control.Y, x, y);
					lastQuadControl = control;
					current = {.X = x, .Y = y};
					lastCommand = command;
				}
				else if (command == 'A' || command == 'a')
				{
					float rx = 0.0F;
					float ry = 0.0F;
					float rotation = 0.0F;
					float x = 0.0F;
					float y = 0.0F;
					bool largeArc = false;
					bool sweep = false;

					if (!scanner.ReadNumber(rx) || !scanner.ReadNumber(ry) ||
						!scanner.ReadNumber(rotation))
					{
						return fail(scanner.Pos, "expected a number");
					}

					if (!scanner.ReadFlag(largeArc))
					{
						return fail(
							scanner.Pos,
							"expected an arc flag (0 or 1)"
						);
					}

					if (!scanner.ReadFlag(sweep))
					{
						return fail(
							scanner.Pos,
							"expected an arc flag (0 or 1)"
						);
					}

					if (!scanner.ReadNumber(x) || !scanner.ReadNumber(y))
					{
						return fail(scanner.Pos, "expected a number");
					}

					bool relative = command == 'a';
					if (relative)
					{
						x += current.X;
						y += current.Y;
					}

					out.ArcTo(rx, ry, rotation, largeArc, sweep, x, y);
					current = {.X = x, .Y = y};
					lastCommand = command;
				}

				first = false;
			}

			if (first)
			{
				return fail(scanner.Pos, "expected a number");
			}
		}

		return {};
	}
}
