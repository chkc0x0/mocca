#pragma once
#include <cstdint>

namespace mocca::detail
{
	class ThreadGuard
	{
	public:
		static void Bind();
		static void Unbind();

		[[nodiscard]] static auto IsUiThread() -> bool;
		[[nodiscard]] static auto Bound() -> bool;

		static void Violation(const char* what);

		static void SetFatal(bool fatal);
		[[nodiscard]] static auto Fatal() -> bool;

		[[nodiscard]] static auto Violations() -> uint64_t;
		static void ResetViolations();
	};
}

#ifdef DEBUG
#	define mc_assertUiThread(what)                                            \
		do                                                                     \
		{                                                                      \
			if (!::mocca::detail::ThreadGuard::IsUiThread())                   \
			{                                                                  \
				::mocca::detail::ThreadGuard::Violation(what);                 \
			}                                                                  \
		} while (0)
#else
#	define mc_assertUiThread(what) ((void)0)
#endif
