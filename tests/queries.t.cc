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

TEST_CASE("[queries] intersections of shapes that are next to each other") {
  const auto square = rect(0, 0, 10, 10);
  for (const double gap : {0.0, 1e-9, 0.004, 0.006, 1000.0}) {
    CAPTURE(gap);
    const auto next = circle(10 + gap + 5, 5, 5);
    const auto crossing = rect(5, 0, 20, 10);
    for (const auto winding :
         {WindingOperator::NonZero, WindingOperator::EvenOdd,
          WindingOperator::Positive, WindingOperator::Negative}) {
      BooleanOptions opts;
      opts.m_operator = BooleanOperator::Intersection;
      opts.m_winding_opA = opts.m_winding_opB = winding;
      for (const bool removeSlivers : {true, false}) {
        opts.m_remove_slivers = removeSlivers;
        // Also if only the first two do not overlap
        for (const auto &paths : std::vector<std::vector<const IPathSource *>>{
                 {&square, &next},
                 {&next, &square},
                 {&square, &next, &crossing}}) {
          TestPath result;
          CHECK(boolean_op(paths, opts, &result) == BooleanStatus::Ok);
          CHECK(result.cmds.empty());
          CHECK(!hasArea(paths, opts));
        }
      }
    }
  }

  // A single path is resolved, whatever the operator is
  BooleanOptions opts;
  opts.m_operator = BooleanOperator::Intersection;
  TestPath result;
  CHECK(boolean_op({&square}, opts, &result) == BooleanStatus::Ok);
  CHECK(!result.cmds.empty());

  // Invalid input is still reported, also after an empty result
  const auto far = rect(100, 0, 10, 10);
  const auto bad = rect(0, 0, std::nan(""), 10);
  result.cmds.clear();
  CHECK(boolean_op({&square, &far, &bad}, opts, &result) ==
        BooleanStatus::InvalidCoordinate);
  CHECK(result.cmds.empty());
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

TEST_CASE("[queries] area of lines, quads and cubics") {
  CHECK(signed_area(TestPath()) == 0);
  // Far away, where a sum relative to (0, 0) would lose precision
  CHECK(signed_area(rect(1e9, 1e9, 10, 20)) == doctest::Approx(200));
  CHECK(signed_area(polygon({{0, 0}, {0, 10}, {10, 10}, {10, 0}})) ==
        doctest::Approx(-100));

  // The area of a parabola is 2/3 of the box around it
  TestPath arch;
  arch.move_to(10, 0);
  arch.quad_to(5, 20, 0, 0);
  CHECK(signed_area(arch) == doctest::Approx(200.0 / 3));

  // y = 3 t^2 (1 - t) over x = 1 - t, which is 1/4
  TestPath cubic;
  cubic.move_to(1, 0);
  cubic.cubic_to(2.0 / 3, 0, 1.0 / 3, 1, 0, 0);
  CHECK(signed_area(cubic) == doctest::Approx(0.25));

  // Parts that overlap count twice, unless they are resolved
  auto twice = rect(0, 0, 10, 10);
  rect(0, 0, 10, 10).stream_to(twice);
  CHECK(signed_area(twice) == doctest::Approx(200));
  TestPath resolved;
  REQUIRE(boolean_op({&twice}, {}, &resolved) == BooleanStatus::Ok);
  CHECK(signed_area(resolved) == doctest::Approx(100));
}

TEST_CASE("[queries] bounds are those of the curve, not its control points") {
  CHECK(!bounds(TestPath()));

  // No height, but still something
  TestPath line;
  line.move_to(5, 1);
  line.line_to(2, 1);
  const auto flat = bounds(line);
  REQUIRE(flat);
  CHECK(flat->m_left == 2);
  CHECK(flat->m_right == 5);
  CHECK(flat->m_top == 1);
  CHECK(flat->m_bottom == 1);

  TestPath arch;
  arch.move_to(0, 0);
  arch.quad_to(5, 20, 10, 0);
  const auto box = bounds(arch);
  REQUIRE(box);
  CHECK(box->m_left == 0);
  CHECK(box->m_right == 10);
  CHECK(box->m_top == 0);
  CHECK(box->m_bottom == doctest::Approx(10));
}

TEST_CASE("[queries] points at the height of corners and extrema") {
  // Rays from these points go through corners, along edges, and touch curves
  const auto diamond = polygon({{10, 0}, {20, 10}, {10, 20}, {0, 10}});
  CHECK(winding_at(diamond, 5, 10) == 1);
  CHECK(winding_at(diamond, -5, 10) == 0);
  CHECK(winding_at(diamond, 5, 0) == 0);
  CHECK(winding_at(diamond, 5, 20) == 0);
  const auto square = rect(0, 0, 10, 10);
  CHECK(winding_at(square, -5, 0) == 0);
  CHECK(winding_at(square, -5, 10) == 0);
  const auto round = circle(10, 10, 10);
  CHECK(winding_at(round, 5, 10) == 1);
  for (const double y : {0.0, 10.0, 20.0}) {
    CHECK(winding_at(round, -5, y) == 0);
  }
}

TEST_CASE("[queries] contains applies the winding operator") {
  auto path = rect(0, 0, 30, 30);
  rect(10, 10, 10, 10).stream_to(path);
  path.cmds.pop_back();  // Implicitly closed
  CHECK(winding_at(path, 15, 15) == 2);
  CHECK(contains(path, 15, 15));
  CHECK(contains(path, 15, 15, WindingOperator::Positive));
  CHECK(!contains(path, 15, 15, WindingOperator::EvenOdd));
  CHECK(!contains(path, 15, 15, WindingOperator::Negative));
  CHECK(contains(path, 5, 5, WindingOperator::EvenOdd));
  CHECK(!contains(path, 40, 5));
}

TEST_CASE("[queries][random] area, bounds and points match flattened paths") {
  for (unsigned seed = 1; seed <= 60; ++seed) {
    CAPTURE(seed);
    Random random(seed);
    auto path = random.polygon(5, 20);
    random.curves(4, seed % 2 == 0).stream_to(path);
    const auto lines = flatten(path, 1024);

    double area = 0;
    PathBounds box{1e9, 1e9, -1e9, -1e9};
    for (const auto &[a, b] : lines) {
      area += (a.x * b.y - b.x * a.y) / 2;
      box = {std::min(box.m_left, a.x), std::min(box.m_top, a.y),
             std::max(box.m_right, a.x), std::max(box.m_bottom, a.y)};
    }
    CHECK(std::abs(signed_area(path) - area) < 0.05);
    const auto actual = bounds(path);
    REQUIRE(actual);
    CHECK(std::abs(actual->m_left - box.m_left) < 1e-3);
    CHECK(std::abs(actual->m_top - box.m_top) < 1e-3);
    CHECK(std::abs(actual->m_right - box.m_right) < 1e-3);
    CHECK(std::abs(actual->m_bottom - box.m_bottom) < 1e-3);

    int bad = 0;
    for (int i = 0; i < 200; ++i) {
      // At the height of a corner every other time
      auto pt = random.point();
      if (i % 2 == 0) {
        pt.y = std::round(pt.y / 20) * 20;
      }
      if (!isNear(lines, pt, 0.01)) {
        for (const auto winding :
             {WindingOperator::NonZero, WindingOperator::EvenOdd,
              WindingOperator::Positive, WindingOperator::Negative}) {
          bad += contains(path, pt.x, pt.y, winding) !=
                 isInside(lines, pt, winding);
        }
      }
    }
    CHECK(bad == 0);
  }
}
