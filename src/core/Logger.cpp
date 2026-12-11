#include "core/Application.h"
#include <atomic>
#include <csignal>
#include <cstdio>
#include <mutex>
#include <print>

namespace mocca
{
	std::mutex Logger::mutex;
	LogCallback Logger::callback{nullptr};
	void* Logger::logUserData{nullptr};
	std::atomic<ErrorCode> Logger::lastError{ErrorCode::None};

	void Logger::SetLogCallback(LogCallback cb, void* userData)
	{
		std::scoped_lock lock{mutex};
		callback = std::move(cb);
		logUserData = userData;
	}

	auto Logger::GetLastError() -> ErrorCode
	{
		return lastError.load(std::memory_order_relaxed);
	}

	void Logger::Log(LogMessage& message)
	{
		LogCallback cb;
		void* user = nullptr;
		{
			std::scoped_lock lock{mutex};
			cb = callback;
			user = logUserData;
		}

		if (cb == nullptr)
		{
			if (message.Severity == LogLevel::Error)
			{
				std::fprintf(
					stderr,
					"err (%.*s:%d): %.*s\nif you see this, it means an error "
					"occurred but you havent set up a log callback for mocca\n",
					static_cast<int>(message.File.size()),
					message.File.data(),
					message.Line,
					static_cast<int>(message.Message.size()),
					message.Message.data()
				);
				goto fail;
			}
			return;
		}

		cb(message, user);
		lastError.store(message.Code, std::memory_order_relaxed);

	fail:
		if (message.Code == ErrorCode::AssertFailed)
		{
#ifdef DEBUG
#	ifdef _WIN32
			__debugbreak();
#	elifdef __clang__
			__builtin_debugtrap();
#	elif defined(__unix__) || defined(__APPLE__)
			std::raise(SIGTRAP);
#	else
			((void)0);
#	endif
#else
			abort();
#endif
		}
	}

	void Application::SetDefaultLogCallback()
	{
		Logger::SetLogCallback(
			[](const LogMessage& message, void* user) -> void
			{
				char buf[9];
				auto tm = time(nullptr);
				buf[strftime(buf, sizeof(buf), "%H:%M:%S", localtime(&tm))] =
					'\0';

				const char* severityStr = nullptr;

				switch (message.Severity)
				{
				case LogLevel::Debug:
					severityStr = "debug";
					break;
				case LogLevel::Info:
					severityStr = "info";
					break;
				case LogLevel::Warning:
					severityStr = "warning";
					break;
				case LogLevel::Error:
					severityStr = "error";
					break;
				}

				std::fprintf(
					stderr,
					"%s %s (%.*s:%d): %.*s\n",
					buf,
					severityStr,
					static_cast<int>(message.File.size()),
					message.File.data(),
					message.Line,
					static_cast<int>(message.Message.size()),
					message.Message.data()
				);
			}
		);
	}

	void Logger::LogImpl(
		LogLevel severity,
		std::string_view message,
		std::string_view file,
		std::string_view function,
		int line,
		ErrorCode code,
		std::format_args args
	)
	{
		auto msg = std::vformat(message, args);
		Log(severity, msg, file, function, line, code);
	}

	void Logger::LogImpl(
		LogLevel severity,
		std::string_view message,
		std::string_view file,
		std::string_view function,
		int line,
		ErrorCode code
	)
	{
		LogMessage logMessage{
			.Severity = severity,
			.Message = message,
			.File = file,
			.Function = function,
			.Line = line,
			.Code = code,
		};
		Log(logMessage);
	}
}
