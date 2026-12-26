// Copyright (C) 2026 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

/// Checks the questions of `fl_queries.h`

#include "flbool/fl_queries.h"
#include "test_path.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <vector>

using namespace flbool;
using namespace flbool::test;

namespace {

bool hasArea(const std::vector<const IPathSource *> &paths,
             BooleanOptions opts) {
  bool result = false;
  REQUIRE(has_area(paths, opts, &result) == BooleanStatus::Ok);
  return result;
}

bool hasArea(const TestPath &a, const TestPath &b, BooleanOperator op) {
  BooleanOptions opts;
  opts.m_operator = op;
  return hasArea({&a, &b}, opts);
}

}  // namespace

TEST_CASE("[queries] has_area: do two shapes overlap?") {
  constexpr auto kOp = BooleanOperator::Intersection;
  const auto square = rect(0, 0, 10, 10);
  CHECK(hasArea(square, rect(5, 5, 10, 10), kOp));
  CHECK(hasArea(square, rect(2, 2, 2, 2), kOp));
  CHECK(!hasArea(square, rect(20, 0, 10, 10), kOp));
  // Only an edge or a corner, also if their bounds overlap
  CHECK(!hasArea(square, rect(10, 0, 10, 10), kOp));
  CHECK(!hasArea(square, rect(10, 10, 10, 10), kOp));
  CHECK(!hasArea(polygon({{0, 0}, {10, 0}, {0, 10}}),
                 polygon({{10, 0}, {10, 10}, {0, 10}}), kOp));
  CHECK(!hasArea(square, TestPath(), kOp));
}

TEST_CASE("[queries] has_area: is a shape inside of another one?") {
  constexpr auto kOp = BooleanOperator::AWithoutB;
  const auto square = rect(0, 0, 10, 10);
  CHECK(!hasArea(rect(2, 2, 5, 5), square, kOp));
  CHECK(!hasArea(rect(0, 0, 5, 5), square, kOp));
  CHECK(!hasArea(square, square, kOp));
  CHECK(hasArea(square, rect(2, 2, 5, 5), kOp));
  CHECK(hasArea(rect(5, 5, 10, 10), square, kOp));
}

TEST_CASE("[queries] has_area: are two shapes the same?") {
  constexpr auto kOp = BooleanOperator::Exclusion;
  const auto shape = circle(50, 50, 40);
  CHECK(!hasArea(shape, shape, kOp));
  CHECK(hasArea(shape, circle(50, 50, 41), kOp));
  // Drawn in another way
  CHECK(!hasArea(rect(0, 0, 10, 10),
                 polygon({{10, 10}, {10, 0}, {5, 0}, {0, 0}, {0, 10}}), kOp));

  // Moved by less than what rounding can do. Slivers are only ignored if they
  // would be removed from a result as well.
  const auto moved = circle(50.015, 50, 40);
  BooleanOptions opts;
  opts.m_operator = kOp;
  CHECK(!hasArea({&shape, &moved}, opts));
  opts.m_remove_slivers = false;
  CHECK(hasArea({&shape, &moved}, opts));
}

TEST_CASE("[queries] has_area: number of paths, and invalid input") {
  const auto a = rect(0, 0, 10, 10);
  CHECK(!hasArea({}, {}));
  CHECK(!hasArea({nullptr}, {}));
  CHECK(hasArea({nullptr, &a}, {}));

  // The winding operator decides if a single path has an area
  BooleanOptions opts;
  opts.m_winding_opA = WindingOperator::Negative;
  CHECK(!hasArea({&a}, opts));

  bool result = true;
  CHECK(has_area({&a}, {}, nullptr) == BooleanStatus::NoResult);
  opts.m_snap_round_tolerance = 0;
  CHECK(has_area({&a}, opts, &result) == BooleanStatus::InvalidTolerance);
  const auto bad = rect(0, 0, std::nan(""), 10);
  CHECK(has_area({&a, &bad}, {}, &result) == BooleanStatus::InvalidCoordinate);
}

TEST_CASE("[queries][random] has_area is the same as an empty result") {
  int emptyCount = 0;
  for (unsigned seed = 1; seed <= 300; ++seed) {
    CAPTURE(seed);
    // Small shapes on a coarse grid, so that many only touch
    Random random(seed);
    auto small = [&random](TestPath path) {
      const auto offset = random.point();
      for (auto &cmd : path.cmds) {
        for (Pt *p : {&cmd.c0, &cmd.c1, &cmd.p}) {
          *p = {std::round(p->x / 100 + offset.x / 50) * 10,
                std::round(p->y / 100 + offset.y / 50) * 10};
        }
      }
      return path;
    };
    const auto a = small(random.polygon(4));
    const auto b = small(random.curves(3, seed % 2 == 0));
    const auto c = small(random.polygon(4));
    for (const auto op : kOperators) {
      CAPTURE(int(op));
      BooleanOptions opts;
      opts.m_operator = op;
      for (const auto &paths : std::vector<std::vector<const IPathSource *>>{
               {&a, &b}, {&a, &b, &c}}) {
        TestPath result;
        REQUIRE(boolean_op(paths, opts, &result) == BooleanStatus::Ok);
        CHECK(hasArea(paths, opts) == !result.cmds.empty());
        emptyCount += result.cmds.empty();
      }
    }
  }
  CHECK(emptyCount > 100);
}
