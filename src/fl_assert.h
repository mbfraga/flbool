// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the MIT license.
//
// Author: Martin B. Fraga

#pragma once

/// Set via cmake
#if !defined(NDEBUG) || defined(FL_ENABLE_RUNTIME_ASSERTS)

#include <cstdlib>
#include <iostream>
#include <string_view>

///== Platform-specific debug break ==

#if defined(_MSC_VER)
#include <intrin.h>
#define DEBUG_BREAK() __debugbreak()
#elif defined(__GNUC__) || defined(__clang__)
#define DEBUG_BREAK() __builtin_trap()
#else
#include <csignal>
#define DEBUG_BREAK() std::raise(SIGTRAP)
#endif

///== Handler and Configuration ==

namespace flbool::priv {

// The core function that is called when an assertion fails.
inline void handle_runtime_assert(std::string_view expression,
                                  std::string_view file, int line,
                                  std::string_view message) {
  std::cerr << "Assertion Failed: " << expression << "\n"
            << "Message:  " << (message.empty() ? "None" : message) << "\n"
            << "Location: " << file << ":" << line << "\n" << std::flush;

  DEBUG_BREAK();
  std::abort();  //< Fallback to DEBUG_BREAK
}

}  // namespace flbool

/// == Macro Definitions ==

/// This helper macro allows us to have an optional message in RUNTIME_ASSERT.
#define GET_ASSERT_MACRO(_1, _2, NAME, ...) NAME

// Defines RUNTIME_ASSERT(expression) for calls with no message.
#define ASSERT_NO_MSG(expression)                                        \
  do {                                                                   \
    if (!(expression)) {                                                 \
      flbool::priv::handle_runtime_assert(#expression, __FILE__,         \
                                                  __LINE__, "");         \
    }                                                                    \
  } while (false)

// Defines RUNTIME_ASSERT(expression, message) for calls with a message.
#define ASSERT_WITH_MSG(expression, message)                             \
  do {                                                                   \
    if (!(expression)) {                                                 \
      flbool::priv::handle_runtime_assert(#expression, __FILE__,         \
                                                  __LINE__, message);    \
    }                                                                    \
  } while (false)

///  @brief An assertion that is active in both Debug and Release builds.
///  Its halting behavior can be configured at runtime with
///  set_runtime_assert_halt().
///
///  @param expression The boolean expression to check.
///  @param ... An optional message (string literal or std::string_view) to
///  print on failure.
#define FL_ASSERT(...) \
  GET_ASSERT_MACRO(__VA_ARGS__, ASSERT_WITH_MSG, ASSERT_NO_MSG)(__VA_ARGS__)

#else
#define FL_ASSERT(...) ((void)0);
#endif
