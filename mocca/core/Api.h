#pragma once

#if defined(_WIN32) && defined(mc_shared)
#	if defined(mc_building)
#		define mc_api __declspec(dllexport)
#	else
#		define mc_api __declspec(dllimport)
#	endif
#elif defined(__GNUC__) || defined(__clang__)
#	define mc_api __attribute__((visibility("default")))
#else
#	define mc_api
#endif
