// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#pragma once

/// Set via cmake
#if !defined(NDEBUG) || defined(FL_ENABLE_RUNTIME_ASSERTS)

#include <cstdio>
#include <cstdlib>
#include <string_view>

#if defined(_MSC_VER)
#include <intrin.h>
#define FL_DEBUG_BREAK() __debugbreak()
#elif defined(__GNUC__) || defined(__clang__)
#define FL_DEBUG_BREAK() __builtin_trap()
#else
#include <csignal>
#define FL_DEBUG_BREAK() std::raise(SIGTRAP)
#endif

namespace flbool::priv {

[[noreturn]] inline void handle_runtime_assert(std::string_view expression,
                                               std::string_view file,
                                               int line,
                                               std::string_view message) {
  if (message.empty()) {
    message = "None";
  }
  std::fprintf(stderr,
               "Assertion Failed: %.*s\nMessage:  %.*s\nLocation: %.*s:%d\n",
               int(expression.size()), expression.data(), int(message.size()),
               message.data(), int(file.size()), file.data(), line);
  std::fflush(stderr);

  FL_DEBUG_BREAK();
  std::abort();  //< Fallback to FL_DEBUG_BREAK
}

}  // namespace flbool::priv

#define FL_GET_ASSERT_MACRO(_1, _2, NAME, ...) NAME

#define FL_ASSERT_NO_MSG(expression)                                       \
  do {                                                                     \
    if (!(expression)) {                                                   \
      flbool::priv::handle_runtime_assert(#expression, __FILE__, __LINE__, \
                                          "");                             \
    }                                                                      \
  } while (false)

#define FL_ASSERT_WITH_MSG(expression, message)                            \
  do {                                                                     \
    if (!(expression)) {                                                   \
      flbool::priv::handle_runtime_assert(#expression, __FILE__, __LINE__, \
                                          message);                        \
    }                                                                      \
  } while (false)

///  An assertion that prints a message and stops the program on failure.
///  Active in debug builds, and in release builds if FL_ENABLE_RUNTIME_ASSERTS
///  is defined. Otherwise the expression is not evaluated.
///
///  @param expression The boolean expression to check.
///  @param ... An optional message (string literal or std::string_view) to
///  print on failure.
#define FL_ASSERT(...)                                 \
  FL_GET_ASSERT_MACRO(__VA_ARGS__, FL_ASSERT_WITH_MSG, \
                      FL_ASSERT_NO_MSG)(__VA_ARGS__)

#else
#define FL_ASSERT(...) ((void)0)
#endif
