// Copyright (C) 2026 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

/// Checks the public `boolean_op` against ground truth: a point is inside the
/// result if and only if the operator says so, given whether it is inside each
/// of the inputs, under their winding operators.

#include "flbool/fl_boolean_op.h"
#include "test_path.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <utility>
#include <vector>

using namespace flbool;
using namespace flbool::test;

namespace {

/// Worst error with a snap rounding grid of 1. Points with integer coordinates
/// are then all pins, and often within rounding distance of other edges.
double worstErrorOnUnitGrid(const TestPath &a, const TestPath &b) {
  BooleanOptions opts;
  opts.m_snap_round_tolerance = 1.0;
  return worstError(a, b, opts, 1.5);
}

void checkRandomPairs(
    const std::function<std::pair<TestPath, TestPath>(Random &)> &make,
    unsigned count = 60,
    double scale = 1.0,
    const BooleanOptions &opts = {}) {
  for (unsigned seed = 1; seed <= count; ++seed) {
    CAPTURE(seed);
    Random random(seed);
    const auto [a, b] = make(random);
    CHECK(worstError(a, b, opts, 0.5, scale) <= 1.0);
  }
}

}  // namespace

TEST_CASE("[winding][fixed] rects") {
  CHECK(worstError(rect(10, 10, 50, 50), rect(30, 30, 50, 50)) <= 1.0);
  CHECK(worstError(rect(10, 10, 10, 10), rect(60, 60, 10, 10)) <= 1.0);
  CHECK(worstError(rect(0, 0, 100, 100), rect(20, 20, 30, 30)) <= 1.0);
  CHECK(worstError(rect(0, 0, 50, 50), rect(50, 10, 50, 20)) <= 1.0);
  CHECK(worstError(rect(0, 0, 50, 50), rect(20, 0, 50, 30)) <= 1.0);
  CHECK(worstError(rect(0, 0, 50, 50), rect(0, 0, 50, 50)) <= 1.0);
  CHECK(worstError(rect(40, 0, 20, 100), rect(0, 40, 100, 20)) <= 1.0);
}

TEST_CASE("[winding][fixed] self-crossing star and rect") {
  const auto star = polygon({{50, 0}, {80, 95}, {2, 35}, {98, 35}, {20, 95}});
  CHECK(worstError(star, rect(30, 30, 40, 40)) <= 1.0);
}

TEST_CASE("[winding][fixed] circles") {
  const auto a = circle(300, 300, 250);
  const auto b = circle(400, 400, 250);
  CHECK(worstError(a, b) <= 1.0);
  CHECK(worstError(a, b, BooleanOptions{}.with_pixel_tolerance(1.0)) <= 1.0);
  CHECK(worstError(a, a) <= 1.0);
}

TEST_CASE("[winding][fixed] circle and rect") {
  CHECK(worstError(circle(100, 100, 80), rect(0, 90, 200, 20)) <= 1.0);
  CHECK(worstError(circle(50, 50, 50), rect(50, 50, 80, 80)) <= 1.0);
  CHECK(worstError(circle(300, 300, 250), rect(300, 300, 400, 400)) <= 1.0);
}

TEST_CASE("[winding][fixed] figure returns to its start and continues") {
  TestPath bowtie;
  bowtie.move_to(50, 50);
  bowtie.line_to(0, 0);
  bowtie.line_to(0, 100);
  bowtie.line_to(50, 50);
  bowtie.line_to(100, 100);
  bowtie.line_to(100, 0);
  bowtie.line_to(50, 50);
  bowtie.close();
  CHECK(worstError(bowtie, rect(20, 40, 60, 20)) <= 1.0);
}

TEST_CASE("[winding][fixed] drawing after close without move_to") {
  // The second figure starts at the start of the first
  auto path = rect(50, 50, 40, 40);
  path.line_to(10, 50);
  path.line_to(10, 10);
  path.close();
  CHECK(worstError(path, rect(20, 20, 50, 50)) <= 1.0);
}

TEST_CASE("[winding][fixed] open figures are implicitly closed") {
  auto open = [](TestPath path) {
    std::erase_if(path.cmds, [](const auto &cmd) { return cmd.type == 'Z'; });
    return path;
  };
  CHECK(worstError(open(rect(10, 10, 50, 50)), open(rect(30, 30, 50, 50))) <=
        1.0);

  // Not only the last figure
  auto two = open(rect(10, 10, 30, 30));
  for (const auto &cmd : rect(60, 60, 30, 30).cmds) {
    two.cmds.push_back(cmd);
  }
  CHECK(worstError(two, rect(20, 20, 60, 60)) <= 1.0);
}

TEST_CASE("[winding][fixed] simplify tolerance limits the cubic error") {
  // Far from a pair of quads
  TestPath path;
  path.move_to(0, 0);
  path.cubic_to(300, 200, -100, 200, 200, 0);
  path.close();
  CHECK(worstError(path, rect(-50, 60, 300, 40)) <= 1.0);
}

TEST_CASE("[winding][fixed] empty operands follow the operator") {
  const auto shape = rect(0, 0, 10, 10);
  const TestPath empty;

  for (auto op : kOperators) {
    CAPTURE(int(op));
    BooleanOptions opts;
    opts.m_operator = op;

    TestPath shapeFirst, emptyFirst, bothEmpty;
    CHECK(boolean_op({&shape, &empty}, opts, &shapeFirst) == BooleanStatus::Ok);
    CHECK(boolean_op({&empty, &shape}, opts, &emptyFirst) == BooleanStatus::Ok);
    CHECK(boolean_op({&empty, &empty}, opts, &bothEmpty) == BooleanStatus::Ok);

    CHECK(isInside(flatten(shapeFirst), {5, 5}) == expected(true, false, op));
    CHECK(isInside(flatten(emptyFirst), {5, 5}) == expected(false, true, op));
    CHECK(bothEmpty.cmds.empty());
  }
}

TEST_CASE("[winding][fixed] zero and negative zero are the same point") {
  // Rounding may give either, and edges only cancel out if their points match
  const auto a = rect(0, 0, 20, 20);
  const auto b = polygon({{-0.0, -0.0}, {20, -0.0}, {20, 20}, {-0.0, 20}});

  for (auto op : {BooleanOperator::Exclusion, BooleanOperator::AWithoutB,
                  BooleanOperator::BWithoutA}) {
    BooleanOptions opts;
    opts.m_operator = op;
    TestPath result;
    REQUIRE(boolean_op({&a, &b}, opts, &result) == BooleanStatus::Ok);
    CHECK(result.cmds.empty());
  }
}

TEST_CASE("[winding][fixed] stitching cubics of a few pixels") {
  TestPath a;
  a.move_to(2.5, 1.6);
  a.cubic_to(1.5, 0.9, 1.5, 4.8, 3.4, 2);
  a.cubic_to(1.9, 0.6, 4.1, 4.2, 2.8, 2.3);
  a.cubic_to(0.7, 2.6, 3.8, 4.6, 0.5, 3.9);
  a.cubic_to(4.3, 2.7, 0.8, 0.5, 2.5, 1.6);
  a.close();
  TestPath b;
  b.move_to(1.3, 2.8);
  b.cubic_to(3, 3.1, 1, 0, 3.9, 4.7);
  b.cubic_to(3.7, 0.3, 4.9, 1.7, 4.4, 3.2);
  b.cubic_to(0.2, 4, 4.6, 3.3, 4.6, 4.9);
  b.cubic_to(1.5, 2.3, 4.8, 4.5, 1.3, 2.8);
  b.close();

  BooleanOptions opts;
  opts.m_snap_round_tolerance = 1;
  opts.m_simplify_tolerance = 1;
  opts.m_split_quad_tolerance = 1e4;

  for (auto op : kOperators) {
    CAPTURE(int(op));
    opts.m_operator = op;
    TestPath result;
    REQUIRE(boolean_op({&a, &b}, opts, &result) == BooleanStatus::Ok);
    // A stitched loop used to get two nodes at its start
    CHECK(allClosed(result));

    // The first curve of `a` used to be stitched from its end to its start,
    // which removed this region
    if (op == BooleanOperator::Union || op == BooleanOperator::Intersection) {
      CHECK(isInside(flatten(result), {2.4, 2.4}));
    }
  }
}

/// Circle whose curves are mirrored around its center and/or reversed. This
/// only changes where it starts and its direction.
struct CircleVariant {
  bool mirrorX;
  bool mirrorY;
  bool reverse;

  [[nodiscard]] TestPath make(Pt center, double r) const {
    auto path = circle(center.x, center.y, r);
    for (auto &cmd : path.cmds) {
      for (Pt *p : {&cmd.c0, &cmd.c1, &cmd.p}) {
        *p = {mirrorX ? 2 * center.x - p->x : p->x,
              mirrorY ? 2 * center.y - p->y : p->y};
      }
    }
    if (!reverse) {
      return path;
    }

    // One closed figure: M C C C C Z
    const auto &cmds = path.cmds;
    TestPath out;
    out.move_to(cmds[4].p.x, cmds[4].p.y);
    for (size_t i = 4; i > 0; --i) {
      const auto &c = cmds[i];
      const auto to = cmds[i - 1].p;
      out.cubic_to(c.c1.x, c.c1.y, c.c0.x, c.c0.y, to.x, to.y);
    }
    out.close();
    return out;
  }
};

/// Calls check(a, b) for a circle and every variant of a second one, in both
/// orders. The second one is moved by `offset`, relative to the radius.
void forCircleVariants(
    Pt offset,
    const std::function<void(const TestPath &, const TestPath &)> &check,
    unsigned count = 20) {
  for (int variant = 0; variant < 8; ++variant) {
    const CircleVariant v{(variant & 1) != 0, (variant & 2) != 0,
                          (variant & 4) != 0};
    CAPTURE(v.mirrorX);
    CAPTURE(v.mirrorY);
    CAPTURE(v.reverse);
    for (unsigned seed = 1; seed <= count; ++seed) {
      CAPTURE(seed);
      // Not on round numbers, so that mirrored points have rounding errors
      Random random(seed);
      const auto c = random.point();
      const double r = random.between(20, 250);
      const auto a = circle(c.x, c.y, r);
      const auto b = v.make({c.x + offset.x * r, c.y + offset.y * r}, r);
      check(a, b);
      check(b, a);
    }
  }
}

/// Whether path is a single closed figure of `count` cubics and nothing else
void checkOneFigureOfCubics(const TestPath &path, size_t count) {
  REQUIRE(path.cmds.size() == count + 2);
  CHECK(path.cmds.front().type == 'M');
  CHECK(path.cmds.back().type == 'Z');
  CHECK(std::ranges::count(path.cmds, 'C', &TestPath::Cmd::type) ==
        std::ptrdiff_t(count));
}

TEST_CASE("[winding][stitch] circle and its mirrored or reversed copy") {
  // The edges overlap, so each piece of the result may come from either circle.
  // They used to stay in pieces wherever that changed.
  for (auto opts :
       {BooleanOptions{}, BooleanOptions{}.with_pixel_tolerance()}) {
    CAPTURE(opts.m_split_quad_tolerance);
    CAPTURE(opts.m_flatten_tolerance);
    forCircleVariants({0, 0}, [&](const TestPath &a, const TestPath &b) {
      for (auto op : kOperators) {
        CAPTURE(int(op));
        opts.m_operator = op;
        TestPath result;
        REQUIRE(boolean_op({&a, &b}, opts, &result) == BooleanStatus::Ok);
        if (op == BooleanOperator::Union ||
            op == BooleanOperator::Intersection) {
          checkOneFigureOfCubics(result, 4);
        } else {
          CHECK(result.cmds.empty());
        }
      }
    });
  }
}

TEST_CASE("[winding][stitch] circle and a moved, mirrored or reversed one") {
  struct Case {
    Pt offset;
    size_t curves;  ///< Of the union
  };
  // Each circle keeps 2 whole curves and 2 parts if moved along an axis, or 2
  // whole curves and 1 part if moved along both
  for (const auto &[offset, curves] :
       {Case{{0.4, 0}, 8}, Case{{0, 0.4}, 8}, Case{{0.4, 0.4}, 6}}) {
    CAPTURE(offset.x);
    CAPTURE(offset.y);
    forCircleVariants(offset, [&](const TestPath &a, const TestPath &b) {
      TestPath result;
      REQUIRE(boolean_op({&a, &b}, {}, &result) == BooleanStatus::Ok);
      checkOneFigureOfCubics(result, curves);
    });
    // Slower, so not with every seed
    forCircleVariants(
        offset,
        [](const TestPath &a, const TestPath &b) {
          CHECK(worstError(a, b) <= 1.0);
        },
        1);
  }
}

TEST_CASE("[winding][random] stitched cubics are closed") {
  for (unsigned seed = 1; seed <= 60; ++seed) {
    CAPTURE(seed);
    Random random(seed);
    const auto a = random.curves(4, true);
    const auto b = random.curves(4, true);
    for (auto op : kOperators) {
      BooleanOptions opts;
      opts.m_operator = op;
      TestPath result;
      REQUIRE(boolean_op({&a, &b}, opts, &result) == BooleanStatus::Ok);
      CHECK(allClosed(result));
    }
  }
}

TEST_CASE("[winding][fixed] winding operators only apply to the inputs") {
  // The direction of the result does not follow that of the inputs
  for (bool reverse : {false, true}) {
    CAPTURE(reverse);
    auto box = [reverse](double x) {
      return reverse ? polygon({{x, 0}, {x, 10}, {x + 10, 10}, {x + 10, 0}})
                     : rect(x, 0, 10, 10);
    };
    const auto a = box(0);
    const auto b = box(5);
    const auto c = box(20);

    BooleanOptions opts;
    opts.m_winding_opA = opts.m_winding_opB =
        reverse ? WindingOperator::Negative : WindingOperator::Positive;
    TestPath result;
    REQUIRE(boolean_op({&a, &b, &c}, opts, &result) == BooleanStatus::Ok);
    const auto lines = flatten(result);
    CHECK(isInside(lines, {2, 5}));
    CHECK(isInside(lines, {12, 5}));
    CHECK(isInside(lines, {25, 5}));
    CHECK(!isInside(lines, {17, 5}));
  }
}

TEST_CASE("[winding][fixed] defaults are those of a pixel size of 1") {
  const BooleanOptions defaults;
  // Not from the defaults, to check that everything is set
  BooleanOptions opts;
  opts.m_flatten_tolerance = opts.m_simplify_tolerance = 7;
  opts.m_snap_round_tolerance = opts.m_split_quad_tolerance = 7;
  opts = opts.with_pixel_tolerance(1.0);
  CHECK(opts.m_flatten_tolerance == defaults.m_flatten_tolerance);
  CHECK(opts.m_simplify_tolerance == defaults.m_simplify_tolerance);
  CHECK(opts.m_snap_round_tolerance == defaults.m_snap_round_tolerance);
  CHECK(opts.m_split_quad_tolerance == defaults.m_split_quad_tolerance);
}

TEST_CASE("[winding][fixed] pixel tolerance does not depend on the scale") {
  const auto a = circle(300, 300, 250);
  // Not symmetric, that hides errors in the intersections
  const auto b = circle(437, 361, 190);
  TestPath reference;
  REQUIRE(boolean_op({&a, &b}, BooleanOptions{}.with_pixel_tolerance(1.0),
                     &reference) == BooleanStatus::Ok);

  // Powers of 2, so that scaling is exact
  for (double scale : {1.0 / 1024, 1024.0}) {
    CAPTURE(scale);
    const auto scaledA = scaled(a, scale);
    const auto scaledB = scaled(b, scale);
    TestPath result;
    REQUIRE(boolean_op({&scaledA, &scaledB},
                       BooleanOptions{}.with_pixel_tolerance(scale),
                       &result) == BooleanStatus::Ok);
    result = scaled(result, 1.0 / scale);
    REQUIRE(result.cmds.size() == reference.cmds.size());
    for (size_t i = 0; i < result.cmds.size(); ++i) {
      CHECK(std::abs(result.cmds[i].p.x - reference.cmds[i].p.x) < 1e-6);
      CHECK(std::abs(result.cmds[i].p.y - reference.cmds[i].p.y) < 1e-6);
    }
  }
}

TEST_CASE("[winding][fixed] a null result is rejected") {
  const auto shape = rect(0, 0, 10, 10);
  CHECK(boolean_op({&shape, &shape}, {}, nullptr) == BooleanStatus::NoResult);
  CHECK(boolean_op({}, {}, nullptr) == BooleanStatus::NoResult);
}

TEST_CASE("[winding][fixed] invalid tolerances are rejected") {
  const auto a = rect(0, 0, 10, 10);
  const auto b = rect(5, 5, 10, 10);
  constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();
  constexpr double kInf = std::numeric_limits<double>::infinity();
  TestPath result;

  // The last three are too small, squared distances could underflow
  for (double tolerance : {0.0, -1.0, kNaN, kInf, 1e-151, 1e-165, 1e-310}) {
    CAPTURE(tolerance);
    BooleanOptions opts;
    opts.m_snap_round_tolerance = tolerance;
    CHECK(boolean_op({&a, &b}, opts, &result) ==
          BooleanStatus::InvalidTolerance);
  }
  for (double tolerance : {0.0, -1.0, kNaN}) {
    CAPTURE(tolerance);
    BooleanOptions opts;
    opts.m_flatten_tolerance = tolerance;
    CHECK(boolean_op({&a, &b}, opts, &result) ==
          BooleanStatus::InvalidTolerance);
  }
  CHECK(result.cmds.empty());
}

TEST_CASE("[winding][fixed] the smallest valid tolerance works") {
  BooleanOptions opts;
  opts.m_snap_round_tolerance = 1.0;
  opts.m_simplify_tolerance = 0.5;
  opts.m_split_quad_tolerance = 1e4;
  // Almost equal circles have the smallest distances
  const auto a = circle(0, 0, 8000);
  CHECK(worstError(a, circle(5000, 2000, 8000), opts, 50, 1e-150) == 0);
  CHECK(worstError(a, circle(1, 0, 8000), opts, 50, 1e-150) == 0);
}

TEST_CASE("[winding][fixed] invalid coordinates are rejected") {
  const auto good = rect(0, 0, 10, 10);
  constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();
  constexpr double kInf = std::numeric_limits<double>::infinity();
  TestPath result;

  // The last two are too large for the snap rounding grid
  for (double value : {kNaN, kInf, -kInf, 1e307, 2e12}) {
    CAPTURE(value);
    TestPath line = rect(0, 0, value, 10);
    TestPath quad = good;
    quad.quad_to(5, value, 10, 10);
    TestPath cubic = good;
    cubic.cubic_to(5, 5, value, 5, 10, 10);
    for (const auto *bad : {&line, &quad, &cubic}) {
      CHECK(boolean_op({&good, bad}, {}, &result) ==
            BooleanStatus::InvalidCoordinate);
      CHECK(boolean_op({bad, &good}, {}, &result) ==
            BooleanStatus::InvalidCoordinate);
      CHECK(boolean_op({&good, &good, bad}, {}, &result) ==
            BooleanStatus::InvalidCoordinate);
    }
  }
  CHECK(result.cmds.empty());
}

TEST_CASE("[winding][fixed] very short edges do not leave gaps") {
  // They end in different pixels, so they can not be dropped
  constexpr double kHalf = 4e-11;
  const auto other = rect(50, 50, 1, 1);
  const double shift = 1e-8;  // Pixels are offset by a bit, see kPixelShift
  for (bool quad : {false, true}) {
    for (int i = 0; i < 100; ++i) {
      const double x = 0.105 + 0.01 * i - shift;
      TestPath path;
      path.move_to(0, 0);
      path.line_to(x - kHalf, 0);
      if (quad) {
        path.quad_to(x, 0, x + kHalf, 0);
      } else {
        path.line_to(x + kHalf, 0);
      }
      path.line_to(x + 3, 5);
      path.close();

      TestPath result;
      REQUIRE(boolean_op({&path, &other}, {}, &result) == BooleanStatus::Ok);
      const auto count = [&result](char type) {
        return std::ranges::count(result.cmds, type, &TestPath::Cmd::type);
      };
      CHECK(count('M') == 2);
      CHECK(count('Z') == 2);
    }
  }
}

TEST_CASE("[winding][fixed] very fine grid") {
  // A snap round tolerance of 1e-10 and shapes of 1e-6 units
  const auto star = polygon({{50, 0}, {80, 95}, {2, 35}, {98, 35}, {20, 95}});
  CHECK(worstError(star, rect(30, 30, 40, 40), {}, 0.5, 1e-8) <= 1.0);
  CHECK(worstError(circle(50, 50, 40), star, {}, 0.5, 1e-10) <= 1.0);
}

TEST_CASE("[winding][fixed] shapes smaller than the default epsilon") {
  // A grid of 1e-12 units, and shapes of less than 1e-10
  BooleanOptions opts;
  opts.m_snap_round_tolerance = 1.0;

  SUBCASE("points close to the start do not close the figure") {
    const auto star = polygon({{50, 0}, {80, 95}, {2, 35}, {98, 35}, {20, 95}});
    CHECK(worstError(star, rect(30, 30, 40, 40), opts, 1.5, 1e-12) <= 1.0);
  }
  SUBCASE("different curves are not stitched") {
    // Edges cross halfway, so their pieces look like they continue each other
    CHECK(worstError(rect(0, 0, 40, 40), rect(20, 20, 40, 40), opts, 1.5,
                     1e-12) <= 1.0);
  }
}

TEST_CASE("[winding][fixed] huge quads") {
  // The last ones are close to the largest coordinates that are allowed
  for (double size : {1e8, 1e10, 1.7e11, 2.3e11, 3.1e11}) {
    CAPTURE(size);
    TestPath arch;
    arch.move_to(0, 0);
    arch.quad_to(size, size, 2 * size, 0);
    arch.close();
    const auto half = rect(0.5 * size, -size, 2 * size, 3 * size);

    BooleanOptions opts;
    opts.m_operator = BooleanOperator::Intersection;
    TestPath result;
    REQUIRE(boolean_op({&arch, &half}, opts, &result) == BooleanStatus::Ok);
    const auto lines = flatten(result);
    CHECK(isInside(lines, {1.1 * size, 0.4 * size}));
    CHECK(!isInside(lines, {1.1 * size, 0.6 * size}));
    CHECK(isInside(lines, {0.6 * size, 0.3 * size}));
    CHECK(!isInside(lines, {0.4 * size, 0.2 * size}));
  }
}

TEST_CASE("[winding][fixed] a line over hundreds of vertices is closed") {
  // The first quad is straight, and is flattened into short lines that are all
  // on the line that closes the figure
  TestPath a;
  a.move_to(60000, 100000);
  a.quad_to(60000, 80000, 60000, 60000);
  a.cubic_to(80000, 40000, 20000, 80000, 0, 80000);
  a.quad_to(80000, 40000, 60000, 40000);
  a.close();
  TestPath b;
  b.move_to(0, 20000);
  b.line_to(60000, 60000);
  b.close();

  BooleanOptions opts;
  opts.m_winding_opA = WindingOperator::EvenOdd;
  for (const auto op : kOperators) {
    CAPTURE(int(op));
    opts.m_operator = op;
    TestPath result;
    REQUIRE(boolean_op({&a, &b}, opts, &result) == BooleanStatus::Ok);
    CHECK(allClosed(result));
  }
}

TEST_CASE("[winding][fixed] null paths are ignored") {
  const auto shape = rect(0, 0, 10, 10);
  TestPath result;
  CHECK(boolean_op({nullptr}, {}, &result) == BooleanStatus::Ok);
  CHECK(result.cmds.empty());
  CHECK(boolean_op({nullptr, &shape}, {}, &result) == BooleanStatus::Ok);
  CHECK(isInside(flatten(result), {5, 5}));
}

TEST_CASE("[winding][fixed] rounding does not move edges over pins") {
  CHECK(
      worstErrorOnUnitGrid(
          polygon({{49, 68}, {74, 34}, {35, 102}, {146, 66}, {193, 134}}),
          polygon({{112, 77}, {176, 12}, {146, 70}, {155, 137}, {133, 17}})) <=
      1.0);
  CHECK(worstErrorOnUnitGrid(polygon({{16, 80},
                                      {70, 48},
                                      {26, 84},
                                      {45, 22},
                                      {41, 72},
                                      {61, 93},
                                      {58, 92},
                                      {21, 25}}),
                             polygon({{19, 59},
                                      {70, 89},
                                      {47, 95},
                                      {49, 2},
                                      {10, 24},
                                      {36, 70},
                                      {3, 87},
                                      {24, 95}})) <= 1.0);
}

TEST_CASE("[winding][random] polygons on the snap rounding grid") {
  for (int count : {5, 8, 20}) {
    CAPTURE(count);
    for (unsigned seed = 1; seed <= 60; ++seed) {
      CAPTURE(seed);
      Random random(seed);
      const auto a = random.polygon(count, 1);
      const auto b = random.polygon(count, 1);
      CHECK(worstErrorOnUnitGrid(a, b) <= 1.0);
    }
  }
}

TEST_CASE("[winding][random] polygons, 4 points") {
  checkRandomPairs(
      [](Random &r) { return std::pair{r.polygon(4), r.polygon(4)}; });
}

TEST_CASE("[winding][random] polygons, 7 points") {
  checkRandomPairs(
      [](Random &r) { return std::pair{r.polygon(7), r.polygon(7)}; });
}

TEST_CASE("[winding][random] polygons on a grid, 5 points") {
  checkRandomPairs(
      [](Random &r) { return std::pair{r.polygon(5, 20), r.polygon(5, 20)}; });
}

TEST_CASE("[winding][random] polygons on a grid, 8 points") {
  checkRandomPairs(
      [](Random &r) { return std::pair{r.polygon(8, 20), r.polygon(8, 20)}; });
}

TEST_CASE("[winding][random] many edges cross the sweep line") {
  // Enough for several blocks of the sweep status. Edges overlap on the grid,
  // so equal ones can be in different blocks.
  for (const double grid : {0.0, 10.0}) {
    CAPTURE(grid);
    checkRandomPairs(
        [grid](Random &r) {
          auto a = r.polygon(100, grid);
          return std::pair{a, r.polygon(100, grid)};
        },
        10);
  }
}

TEST_CASE("[winding][random] circle and polygon") {
  checkRandomPairs(
      [](Random &r) { return std::pair{r.circle(), r.polygon(5)}; });
}

TEST_CASE("[winding][random] circles") {
  checkRandomPairs([](Random &r) { return std::pair{r.circle(), r.circle()}; });
}

TEST_CASE("[winding][random] quads") {
  checkRandomPairs([](Random &r) {
    return std::pair{r.curves(3, false), r.curves(3, false)};
  });
}

TEST_CASE("[winding][random] cubics") {
  checkRandomPairs([](Random &r) {
    return std::pair{r.curves(3, true), r.curves(3, true)};
  });
}

TEST_CASE("[winding][fixed] figures that meet at a point stay separate") {
  // Petals of two curves around (100, 100)
  for (int count : {2, 3, 4, 6}) {
    CAPTURE(count);
    TestPath petals;
    for (int i = 0; i < count; ++i) {
      const double angle = 2 * std::acos(-1.0) * i / count;
      const double c = std::cos(angle);
      const double s = std::sin(angle);
      auto at = [&](double x, double y) {
        return Pt{100 + x * c - y * s, 100 + x * s + y * c};
      };
      const auto c0 = at(40, -15);
      const auto tip = at(80, 0);
      const auto c1 = at(40, 15);
      petals.move_to(100, 100);
      petals.quad_to(c0.x, c0.y, tip.x, tip.y);
      petals.quad_to(c1.x, c1.y, 100, 100);
      petals.close();
    }

    TestPath result;
    REQUIRE(boolean_op({&petals, &petals}, {}, &result) == BooleanStatus::Ok);
    CHECK(std::ranges::count(result.cmds, 'M', &TestPath::Cmd::type) == count);
    CHECK(allClosed(result));
    CHECK(crossingsAtNodes(petals, 1) == 0);
    CHECK(crossingsAtNodes(result, 1) == 0);
  }
}

TEST_CASE("[winding][fixed] figures with several shared points do not cross") {
  // Triangles in a ring around (100, 100). Each also touches the next one at
  // its outer corner, so no edge between shared points is closed by itself.
  TestPath ring;
  const int count = 4;
  for (int i = 0; i < count; ++i) {
    auto at = [](double angle, double r) {
      return Pt{100 + r * std::cos(angle), 100 + r * std::sin(angle)};
    };
    const double step = 2 * std::acos(-1.0) / count;
    // Touches the middle of the next one's side
    const auto corner = at((i + 0.4) * step, 80);
    const auto touch = at((i + 1) * step, 40);
    ring.move_to(100, 100);
    ring.line_to(at(i * step, 40).x, at(i * step, 40).y);
    ring.line_to(corner.x, corner.y);
    ring.line_to(touch.x, touch.y);
    ring.line_to(at((i + 0.6) * step, 20).x, at((i + 0.6) * step, 20).y);
    ring.close();
  }
  TestPath result;
  REQUIRE(boolean_op({&ring, &ring}, {}, &result) == BooleanStatus::Ok);
  CHECK(allClosed(result));
  CHECK(crossingsAtNodes(result, 1) == 0);
  CHECK(worstError(ring, ring) <= 1.0);
}

TEST_CASE("[winding][random] figures do not cross at nodes") {
  for (const double pixel : {1.0, 0.01}) {
    CAPTURE(pixel);
    for (unsigned seed = 1; seed <= 150; ++seed) {
      CAPTURE(seed);
      Random random(seed);
      const auto a = random.curves(4, true);
      const auto b = random.curves(4, true);
      for (auto op : kOperators) {
        CAPTURE(int(op));
        BooleanOptions opts;
        opts.m_snap_round_tolerance = pixel;
        opts.m_operator = op;
        TestPath result;
        REQUIRE(boolean_op({&a, &b}, opts, &result) == BooleanStatus::Ok);
        CHECK(crossingsAtNodes(result, 3 * pixel) == 0);
      }
    }
  }
}

TEST_CASE("[winding][random] figures do not depend on the scale") {
  // Scaling by a power of two is exact, so any difference comes from an epsilon
  // that does not scale. Tangents had one, which paired other edges at nodes.
  const double scale = std::ldexp(1.0, -40);
  BooleanOptions opts;
  opts.m_snap_round_tolerance = 1.0;
  auto scaledOpts = opts;
  scaledOpts.m_snap_round_tolerance *= scale;
  scaledOpts.m_simplify_tolerance *= scale;
  scaledOpts.m_split_quad_tolerance *= scale;

  for (const bool cubic : {false, true}) {
    CAPTURE(cubic);
    for (unsigned seed = 1; seed <= 30; ++seed) {
      CAPTURE(seed);
      Random random(seed);
      const auto a = random.curves(4, cubic);
      const auto b = random.curves(4, cubic);
      const auto scaledA = scaled(a, scale);
      const auto scaledB = scaled(b, scale);

      for (auto op : kOperators) {
        CAPTURE(int(op));
        opts.m_operator = scaledOpts.m_operator = op;
        TestPath normal, tiny;
        REQUIRE(boolean_op({&a, &b}, opts, &normal) == BooleanStatus::Ok);
        REQUIRE(boolean_op({&scaledA, &scaledB}, scaledOpts, &tiny) ==
                BooleanStatus::Ok);

        const auto isSame = [](const TestPath::Cmd &l, const TestPath::Cmd &r) {
          const auto equal = [](Pt p, Pt q) {
            return p.x == q.x && p.y == q.y;
          };
          return l.type == r.type && equal(l.c0, r.c0) && equal(l.c1, r.c1) &&
                 equal(l.p, r.p);
        };
        CHECK(std::ranges::equal(normal.cmds, scaled(tiny, 1.0 / scale).cmds,
                                 isSame));
      }
    }
  }
}

TEST_CASE("[winding][random] small shapes on a fine grid") {
  // Epsilons in the sweep must not be larger than areas between grid points
  const double scale = 1.0 / 8192;
  checkRandomPairs(
      [](Random &r) {
        auto a = r.polygon(7);
        return std::pair{a, r.polygon(7)};
      },
      60, scale);
  for (const bool cubic : {false, true}) {
    CAPTURE(cubic);
    checkRandomPairs(
        [cubic](Random &r) {
          auto a = r.curves(4, cubic);
          return std::pair{a, r.curves(4, cubic)};
        },
        60, scale);
  }
}

TEST_CASE("[winding][random] winding operators") {
  using enum WindingOperator;
  for (const auto &[opA, opB] :
       {std::pair{EvenOdd, EvenOdd}, std::pair{EvenOdd, NonZero},
        std::pair{NonZero, EvenOdd}, std::pair{Positive, Negative}}) {
    CAPTURE(int(opA));
    CAPTURE(int(opB));
    BooleanOptions opts;
    opts.m_winding_opA = opA;
    opts.m_winding_opB = opB;
    checkRandomPairs(
        [](Random &r) {
          auto a = r.polygon(8);
          return std::pair{a, r.polygon(8)};
        },
        30, 1.0, opts);
    for (const bool cubic : {false, true}) {
      CAPTURE(cubic);
      checkRandomPairs(
          [cubic](Random &r) {
            auto a = r.curves(4, cubic);
            return std::pair{a, r.curves(4, cubic)};
          },
          15, 1.0, opts);
    }
  }
}

TEST_CASE("[winding][fixed] segments that can not be sorted exactly") {
  // These need the fallback of `SweepStatus::find`
  BooleanOptions opts;
  opts.m_snap_round_tolerance = 1.0;

  SUBCASE("cross products are too large for a double") {
    CHECK(worstError(polygon({{2806841078, 1029222126},
                              {5915717958, 4078423680},
                              {4375848998, 2568112721},
                              {5915717960, 4078423678}}),
                     polygon({{276227015, 7839092302},
                              {5154342050, 2091988754},
                              {2400278475, 5336661835}}),
                     opts, 1.5) <= 1.0);
  }
  SUBCASE("rounded segments still cross by less than a pixel") {
    CHECK(worstError(polygon({{609, 8106},
                              {7953, 3023},
                              {7953, 3022},
                              {609, 8107},
                              {7954, 3024},
                              {7953, 3025},
                              {7954, 3025}}),
                     polygon({{7263, 1724}, {7465, 1829}, {7838, 2029}}), opts,
                     1.5) <= 1.0);
  }
}
