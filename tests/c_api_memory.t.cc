// Copyright (C) 2026 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

/// Checks that the C API frees everything, and reports it if memory runs out.
/// Replaces the global allocation functions to count what is in use, and to
/// fail on demand. What it does otherwise is up to `c_api.c`.

#include <flbool/flbool.h>

#include <doctest/doctest.h>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <new>

namespace {

std::atomic<int> usedCount = 0;

/// Allocations until one fails, never if negative
std::atomic<int> untilFailure = -1;

/// Calls a function again and again, each time with one more allocation until
/// one fails, until it succeeds. It has to free its result. Returns how many
/// calls failed.
template <typename Function>
int check_memory(Function function) {
  const int usedBefore = usedCount;
  for (int failures = 0;; ++failures) {
    untilFailure = failures;
    const flbool_status status = function();
    untilFailure = -1;

    const int usedAfter = usedCount;
    CHECK(usedAfter == usedBefore);
    if (status != FLBOOL_OUT_OF_MEMORY) {
      CHECK(status == FLBOOL_OK);
      return failures;
    }
  }
}

}  // namespace

void *operator new(std::size_t size) {
  if (untilFailure >= 0 && untilFailure-- == 0) {
    throw std::bad_alloc();
  }
  void *result = std::malloc(size > 0 ? size : 1);
  if (!result) {
    throw std::bad_alloc();
  }
  ++usedCount;
  return result;
}

void operator delete(void *memory) noexcept {
  if (memory) {
    --usedCount;
    std::free(memory);
  }
}

void operator delete(void *memory, std::size_t) noexcept {
  operator delete(memory);
}

TEST_CASE("[c_api] nothing leaks, also if memory runs out at any point") {
  // Overlapping shapes with curves, to go through all steps
  const uint8_t cmds[] = {FLBOOL_MOVE_TO, FLBOOL_CUBIC_TO, FLBOOL_CONIC_TO,
                          FLBOOL_CLOSE};
  const double weight = 0.7;
  const double a[] = {0, 0, 0, 60, 80, 60, 90, 0, 45, -30, 0, 0};
  const double b[] = {30, 10, 30, 70, 110, 70, 120, 10, 75, -20, 30, 10};
  const flbool_path paths[] = {{cmds, 4, a, 12, &weight, 1},
                               {cmds, 4, b, 12, &weight, 1}};

  // For functions that return a new result
  auto check_result_memory = [](auto function) {
    return check_memory([&] {
      flbool_result *result = nullptr;
      const flbool_status status = function(&result);
      const bool hasResult = result != nullptr;
      flbool_result_free(result);
      untilFailure = -1;  // Checks allocate as well
      CHECK(hasResult == (status == FLBOOL_OK));
      return status;
    });
  };

  SUBCASE("boolean_op") {
    CHECK(check_result_memory([&](flbool_result **result) {
            return flbool_boolean_op(paths, 2, nullptr, result);
          }) > 50);
  }
  SUBCASE("clip_lines") {
    CHECK(check_result_memory([&](flbool_result **result) {
            return flbool_clip_lines(&paths[0], &paths[1], FLBOOL_INSIDE,
                                     nullptr, result);
          }) > 30);
  }
  SUBCASE("has_area") {
    int32_t result = 0;
    CHECK(check_memory([&] {
            return flbool_has_area(paths, 2, nullptr, &result);
          }) > 30);
  }
  SUBCASE("queries of a path") {
    double area = 0;
    flbool_rect box;
    int32_t count = 0;
    CHECK(check_memory([&] { return flbool_signed_area(paths, &area); }) > 0);
    CHECK(check_memory([&] { return flbool_bounds(paths, &box); }) > 0);
    CHECK(check_memory(
              [&] { return flbool_winding_at(paths, 40, 20, &count); }) > 0);
    CHECK(check_memory([&] {
            return flbool_contains(paths, 40, 20, FLBOOL_NON_ZERO, &count);
          }) > 0);
  }
}
