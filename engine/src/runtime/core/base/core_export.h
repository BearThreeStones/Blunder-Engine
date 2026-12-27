#pragma once

#if defined(_WIN32) || defined(_WIN64)
#  if defined(BLUNDER_CORE_EXPORTS)
#    define BLUNDER_CORE_API __declspec(dllexport)
#  elif defined(BLUNDER_CORE_SHARED)
#    define BLUNDER_CORE_API __declspec(dllimport)
#  else
#    define BLUNDER_CORE_API
#  endif
#elif defined(__GNUC__) || defined(__clang__)
#  if defined(BLUNDER_CORE_EXPORTS) || defined(BLUNDER_CORE_SHARED)
#    define BLUNDER_CORE_API __attribute__((visibility("default")))
#  else
#    define BLUNDER_CORE_API
#  endif
#else
#  define BLUNDER_CORE_API
#endif
