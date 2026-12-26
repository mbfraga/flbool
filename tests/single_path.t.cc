// Copyright (C) 2026 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

/// Checks `boolean_op` with a single path, which removes self-intersections and
/// applies the winding operator

#include "test_path.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <limits>

using namespace flbool;
using namespace flbool::test;

namespace {

TestPath resolve(const TestPath &path,
                 WindingOperator winding = WindingOperator::NonZero,
                 BooleanOperator op = BooleanOperator::Union) {
  BooleanOptions opts;
  opts.m_operator = op;
  opts.m_winding_opA = winding;
  TestPath result;
  REQUIRE(boolean_op({&path}, opts, &result) == BooleanStatus::Ok);
  CHECK(allClosed(result));
  return result;
}

std::ptrdiff_t countOf(const TestPath &path, char type) {
  return std::ranges::count(path.cmds, type, &TestPath::Cmd::type);
}

/// Checks that `result` has the region of `path`, whichever way it is filled
void checkRegion(const TestPath &path,
                 const TestPath &result,
                 WindingOperator winding) {
  const auto lines = flatten(path);
  const auto resultLines = flatten(result);
  Random random(1);
  int bad = 0;
  for (int i = 0; i < 1000; ++i) {
    const auto pt = random.point();
    if (!isNear(lines, pt, 0.5)) {
      const bool isIn = isInside(lines, pt, winding);
      for (const auto op : {WindingOperator::NonZero, WindingOperator::EvenOdd,
                            WindingOperator::Positive}) {
        bad += isInside(resultLines, pt, op) != isIn;
      }
    }
  }
  CHECK(bad == 0);
}

constexpr WindingOperator kWindings[] = {
    WindingOperator::NonZero, WindingOperator::EvenOdd,
    WindingOperator::Positive, WindingOperator::Negative};

}  // namespace

TEST_CASE("[single_path] self-crossing curve") {
  TestPath loop;
  loop.move_to(20, 150);
  loop.cubic_to(280, 0, -80, 0, 180, 150);
  loop.close();

  const auto filled = resolve(loop);
  CHECK(countOf(filled, 'M') == 2);  // They only touch where it crosses itself
  CHECK(crossingsAtNodes(filled, 1) == 0);
  checkRegion(loop, filled, WindingOperator::NonZero);
}

TEST_CASE("[single_path] pentagram") {
  const auto star =
      polygon({{100, 10}, {155, 180}, {10, 75}, {190, 75}, {45, 180}});

  const auto filled = resolve(star);
  CHECK(countOf(filled, 'M') == 1);
  CHECK(countOf(filled, 'L') == 10);
  checkRegion(star, filled, WindingOperator::NonZero);

  // Without the middle, only the 5 tips are left
  const auto tips = resolve(star, WindingOperator::EvenOdd);
  CHECK(countOf(tips, 'M') == 5);
  CHECK(countOf(tips, 'L') == 15);
  CHECK(crossingsAtNodes(tips, 1) == 0);
  checkRegion(star, tips, WindingOperator::EvenOdd);
}

TEST_CASE("[single_path] figures in opposite directions") {
  auto path = rect(10, 10, 100, 100);
  polygon({{60, 60}, {60, 160}, {160, 160}, {160, 60}}).stream_to(path);
  for (const auto winding : kWindings) {
    CAPTURE(int(winding));
    checkRegion(path, resolve(path, winding), winding);
  }
}

TEST_CASE("[single_path] the operator does not matter") {
  const auto shape = rect(10, 10, 100, 100);
  for (const auto op : kOperators) {
    CAPTURE(int(op));
    checkRegion(shape, resolve(shape, WindingOperator::NonZero, op),
                WindingOperator::NonZero);
  }
}

TEST_CASE("[single_path] invalid coordinates are rejected") {
  const auto bad = rect(0, 0, std::numeric_limits<double>::quiet_NaN(), 10);
  TestPath result;
  CHECK(boolean_op({&bad}, {}, &result) == BooleanStatus::InvalidCoordinate);
  CHECK(result.cmds.empty());
}

TEST_CASE("[single_path][random] resolving a result again keeps it") {
  int changedCount = 0;
  for (unsigned seed = 1; seed <= 60; ++seed) {
    CAPTURE(seed);
    Random random(seed);
    const auto path = random.curves(5, seed % 2 == 0);
    for (const auto winding : kWindings) {
      CAPTURE(int(winding));
      const auto once = resolve(path, winding);
      checkRegion(path, once, winding);

      const auto twice = resolve(once);
      checkRegion(path, twice, winding);
      changedCount += countOf(twice, 'M') != countOf(once, 'M');
    }
  }
  // Parts that barely touch may be one figure or two. Happens 4 times now.
  CHECK(changedCount <= 8);
}

TEST_CASE("[single_path][random] resolving polygons again keeps the figures") {
  for (unsigned seed = 1; seed <= 200; ++seed) {
    CAPTURE(seed);
    Random random(seed);
    const auto path = random.polygon(4 + int(seed % 7));
    for (const auto winding : kWindings) {
      CAPTURE(int(winding));
      const auto once = resolve(path, winding);
      CHECK(countOf(resolve(once), 'M') == countOf(once, 'M'));
    }
  }
}
