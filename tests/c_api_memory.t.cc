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
  const uint8_t cmds[] = {FLBOOL_MOVE_TO, FLBOOL_CUBIC_TO, FLBOOL_QUAD_TO,
                          FLBOOL_CLOSE};
  const double a[] = {0, 0, 0, 60, 80, 60, 90, 0, 45, -30, 0, 0};
  const double b[] = {30, 10, 30, 70, 110, 70, 120, 10, 75, -20, 30, 10};
  const flbool_path paths[] = {{cmds, 4, a, 12}, {cmds, 4, b, 12}};

  const int usedBefore = usedCount;
  flbool_status status = FLBOOL_OUT_OF_MEMORY;
  int failures = 0;
  for (; status == FLBOOL_OUT_OF_MEMORY; ++failures) {
    flbool_result *result = nullptr;
    untilFailure = failures;
    status = flbool_boolean_op(paths, 2, nullptr, &result);
    untilFailure = -1;

    const bool hasResult = result != nullptr;
    flbool_result_free(result);
    const int usedAfter = usedCount;
    CHECK(hasResult == (status == FLBOOL_OK));
    CHECK(usedAfter == usedBefore);
  }
  CHECK(status == FLBOOL_OK);
  CHECK(failures > 50);
}
