#include "gfx/Path.h"
#include <charconv>
#include <optional>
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

		auto ScanSign() -> void
		{
			if (!AtEnd() && (Text[Pos] == '+' || Text[Pos] == '-'))
			{
				++Pos;
			}
		}

		auto ScanDigits() -> bool
		{
			bool any = false;
			while (!AtEnd() && isDigit(Text[Pos]))
			{
				++Pos;
				any = true;
			}

			return any;
		}

		auto ScanExponent() -> void
		{
			if (AtEnd() || (Text[Pos] != 'e' && Text[Pos] != 'E'))
			{
				return;
			}

			std::size_t exponent = Pos;
			++Pos;
			ScanSign();

			if (!ScanDigits())
			{
				Pos = exponent;
			}
		}

		auto ReadNumber(float& value) -> bool
		{
			SkipCommaWsp();

			std::size_t start = Pos;

			ScanSign();
			bool digits = ScanDigits();

			if (!AtEnd() && Text[Pos] == '.')
			{
				++Pos;
				digits = ScanDigits() || digits;
			}

			if (!digits)
			{
				Pos = start;
				return false;
			}

			ScanExponent();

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

	struct Pen
	{
		Vector2 Current{};
		Vector2 SubpathStart{};
		Vector2 LastCubicControl{};
		Vector2 LastQuadControl{};
		char LastCommand = '\0';

		[[nodiscard]] auto Offset(float x, float y) const -> Vector2
		{
			return Vector2{.X = Current.X + x, .Y = Current.Y + y};
		}

		[[nodiscard]] auto ReflectedCubic() const -> Vector2
		{
			return Vector2{
				.X = (2.0F * Current.X) - LastCubicControl.X,
				.Y = (2.0F * Current.Y) - LastCubicControl.Y,
			};
		}

		[[nodiscard]] auto ReflectedQuad() const -> Vector2
		{
			return Vector2{
				.X = (2.0F * Current.X) - LastQuadControl.X,
				.Y = (2.0F * Current.Y) - LastQuadControl.Y,
			};
		}
	};

	class PathParser
	{
	public:
		PathParser(std::string_view data, Path& out)
			: _in{.Text = data}, _out(out), _mark(out.Segments().size())
		{
		}

		[[nodiscard]] auto Run() -> Path::ParseError;

	private:
		using MaybeError = std::optional<Path::ParseError>;

		[[nodiscard]] auto _fail(std::string_view message) -> MaybeError
		{
			return _failAt(_in.Pos, message);
		}

		[[nodiscard]] auto _failAt(std::size_t offset, std::string_view message)
			-> MaybeError
		{
			_out.Truncate(_mark);
			return Path::ParseError{
				.Ok = false,
				.Offset = offset,
				.Message = message,
			};
		}

		[[nodiscard]] auto _readNumbers(float* values, std::size_t count)
			-> MaybeError
		{
			for (std::size_t i = 0; i < count; ++i)
			{
				if (!_in.ReadNumber(values[i]))
				{
					return _fail("expected a number");
				}
			}

			return std::nullopt;
		}

		[[nodiscard]] auto _readPoint(bool relative, Vector2& point)
			-> MaybeError;
		[[nodiscard]] auto _command() -> MaybeError;
		[[nodiscard]] auto _segment(char& command, bool first) -> MaybeError;
		[[nodiscard]] auto _moveto(char& command, bool first) -> MaybeError;
		[[nodiscard]] auto _lineto(bool relative) -> MaybeError;
		[[nodiscard]] auto _horizontal(bool relative) -> MaybeError;
		[[nodiscard]] auto _vertical(bool relative) -> MaybeError;
		[[nodiscard]] auto _cubic(bool relative) -> MaybeError;
		[[nodiscard]] auto _smoothCubic(bool relative) -> MaybeError;
		[[nodiscard]] auto _quad(bool relative) -> MaybeError;
		[[nodiscard]] auto _smoothQuad(bool relative) -> MaybeError;
		[[nodiscard]] auto _arc(bool relative) -> MaybeError;

		Scanner _in;
		Path& _out;
		std::size_t _mark;
		Pen _pen;
		bool _haveSubpath = false;
	};

	auto PathParser::_readPoint(bool relative, Vector2& point) -> MaybeError
	{
		float values[2] = {0.0F, 0.0F};
		if (auto error = _readNumbers(values, 2))
		{
			return error;
		}

		point = relative ? _pen.Offset(values[0], values[1])
						 : Vector2{.X = values[0], .Y = values[1]};

		return std::nullopt;
	}

	auto PathParser::_moveto(char& command, bool first) -> MaybeError
	{
		bool relative = command == 'm';

		Vector2 point;
		if (auto error = _readPoint(relative, point))
		{
			return error;
		}

		if (first)
		{
			_out.MoveTo(point.X, point.Y);
			_pen.SubpathStart = point;
			_haveSubpath = true;
		}
		else
		{
			_out.LineTo(point.X, point.Y);
		}

		_pen.Current = point;
		_pen.LastCommand = command;
		command = relative ? 'l' : 'L';

		return std::nullopt;
	}

	auto PathParser::_lineto(bool relative) -> MaybeError
	{
		Vector2 point;
		if (auto error = _readPoint(relative, point))
		{
			return error;
		}

		_out.LineTo(point.X, point.Y);
		_pen.Current = point;
		_pen.LastCommand = relative ? 'l' : 'L';

		return std::nullopt;
	}

	auto PathParser::_horizontal(bool relative) -> MaybeError
	{
		float x = 0.0F;
		if (auto error = _readNumbers(&x, 1))
		{
			return error;
		}

		float target = relative ? _pen.Current.X + x : x;

		_out.LineTo(target, _pen.Current.Y);
		_pen.Current.X = target;
		_pen.LastCommand = relative ? 'h' : 'H';

		return std::nullopt;
	}

	auto PathParser::_vertical(bool relative) -> MaybeError
	{
		float y = 0.0F;
		if (auto error = _readNumbers(&y, 1))
		{
			return error;
		}

		float target = relative ? _pen.Current.Y + y : y;

		_out.LineTo(_pen.Current.X, target);
		_pen.Current.Y = target;
		_pen.LastCommand = relative ? 'v' : 'V';

		return std::nullopt;
	}

	auto PathParser::_cubic(bool relative) -> MaybeError
	{
		float values[6] = {};
		if (auto error = _readNumbers(values, 6))
		{
			return error;
		}

		Vector2 c1{.X = values[0], .Y = values[1]};
		Vector2 c2{.X = values[2], .Y = values[3]};
		Vector2 end{.X = values[4], .Y = values[5]};

		if (relative)
		{
			c1 = _pen.Offset(c1.X, c1.Y);
			c2 = _pen.Offset(c2.X, c2.Y);
			end = _pen.Offset(end.X, end.Y);
		}

		_out.CubicTo(c1.X, c1.Y, c2.X, c2.Y, end.X, end.Y);
		_pen.LastCubicControl = c2;
		_pen.Current = end;
		_pen.LastCommand = relative ? 'c' : 'C';

		return std::nullopt;
	}

	auto PathParser::_smoothCubic(bool relative) -> MaybeError
	{
		float values[4] = {};
		if (auto error = _readNumbers(values, 4))
		{
			return error;
		}

		Vector2 c2{.X = values[0], .Y = values[1]};
		Vector2 end{.X = values[2], .Y = values[3]};

		if (relative)
		{
			c2 = _pen.Offset(c2.X, c2.Y);
			end = _pen.Offset(end.X, end.Y);
		}

		Vector2 c1 = isCubicCommand(_pen.LastCommand) ? _pen.ReflectedCubic()
													  : _pen.Current;

		_out.CubicTo(c1.X, c1.Y, c2.X, c2.Y, end.X, end.Y);
		_pen.LastCubicControl = c2;
		_pen.Current = end;
		_pen.LastCommand = relative ? 's' : 'S';

		return std::nullopt;
	}

	auto PathParser::_quad(bool relative) -> MaybeError
	{
		float values[4] = {};
		if (auto error = _readNumbers(values, 4))
		{
			return error;
		}

		Vector2 control{.X = values[0], .Y = values[1]};
		Vector2 end{.X = values[2], .Y = values[3]};

		if (relative)
		{
			control = _pen.Offset(control.X, control.Y);
			end = _pen.Offset(end.X, end.Y);
		}

		_out.QuadTo(control.X, control.Y, end.X, end.Y);
		_pen.LastQuadControl = control;
		_pen.Current = end;
		_pen.LastCommand = relative ? 'q' : 'Q';

		return std::nullopt;
	}

	auto PathParser::_smoothQuad(bool relative) -> MaybeError
	{
		Vector2 end;
		if (auto error = _readPoint(relative, end))
		{
			return error;
		}

		Vector2 control = isQuadCommand(_pen.LastCommand) ? _pen.ReflectedQuad()
														  : _pen.Current;

		_out.QuadTo(control.X, control.Y, end.X, end.Y);
		_pen.LastQuadControl = control;
		_pen.Current = end;
		_pen.LastCommand = relative ? 't' : 'T';

		return std::nullopt;
	}

	auto PathParser::_arc(bool relative) -> MaybeError
	{
		float head[3] = {};
		if (auto error = _readNumbers(head, 3))
		{
			return error;
		}

		bool largeArc = false;
		if (!_in.ReadFlag(largeArc))
		{
			return _fail("expected an arc flag (0 or 1)");
		}

		bool sweep = false;
		if (!_in.ReadFlag(sweep))
		{
			return _fail("expected an arc flag (0 or 1)");
		}

		Vector2 end;
		if (auto error = _readPoint(relative, end))
		{
			return error;
		}

		_out.ArcTo(head[0], head[1], head[2], largeArc, sweep, end.X, end.Y);
		_pen.Current = end;
		_pen.LastCommand = relative ? 'a' : 'A';

		return std::nullopt;
	}

	auto PathParser::_segment(char& command, bool first) -> MaybeError
	{
		switch (command)
		{
		case 'M':
		case 'm':
			return _moveto(command, first);
		case 'L':
		case 'l':
			return _lineto(command == 'l');
		case 'H':
		case 'h':
			return _horizontal(command == 'h');
		case 'V':
		case 'v':
			return _vertical(command == 'v');
		case 'C':
		case 'c':
			return _cubic(command == 'c');
		case 'S':
		case 's':
			return _smoothCubic(command == 's');
		case 'Q':
		case 'q':
			return _quad(command == 'q');
		case 'T':
		case 't':
			return _smoothQuad(command == 't');
		case 'A':
		case 'a':
			return _arc(command == 'a');
		default:
			return std::nullopt;
		}
	}

	auto PathParser::_command() -> MaybeError
	{
		std::size_t offset = _in.Pos;
		char command = _in.Text[_in.Pos];

		if (!isCommand(command))
		{
			return _failAt(offset, "expected a path command");
		}

		if (!_haveSubpath && command != 'M' && command != 'm')
		{
			return _failAt(offset, "path data must begin with a moveto");
		}

		++_in.Pos;

		if (command == 'Z' || command == 'z')
		{
			_out.Close();
			_pen.Current = _pen.SubpathStart;
			_pen.LastCommand = command;
			return std::nullopt;
		}

		bool first = true;

		while (true)
		{
			_in.SkipCommaWsp();
			if (!_in.NumberAhead())
			{
				break;
			}

			if (auto error = _segment(command, first))
			{
				return error;
			}

			first = false;
		}

		if (first)
		{
			return _fail("expected a number");
		}

		return std::nullopt;
	}

	auto PathParser::Run() -> Path::ParseError
	{
		_in.SkipWsp();
		if (_in.AtEnd())
		{
			return {};
		}

		while (!_in.AtEnd())
		{
			_in.SkipWsp();
			if (_in.AtEnd())
			{
				break;
			}

			if (auto error = _command())
			{
				return *error;
			}
		}

		return {};
	}

	auto Path::ParsePathData(std::string_view data, Path& out) -> ParseError
	{
		return PathParser(data, out).Run();
	}
}
