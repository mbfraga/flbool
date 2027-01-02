// Copyright (C) 2026 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

/// Conics, from their math to the results of operations

#include "fl_conic.h"
#include "fl_curve.h"
#include "fl_curve_follower.h"
#include "fl_path_graph_storage.h"
#include "fl_path_simplify.h"

#include "flbool/fl_queries.h"

#include "test_path.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <variant>
#include <vector>

using namespace flbool;
using namespace flbool::test;

namespace {

/// Of their control points, if both ends have a weight of 1
constexpr double kWeights[] = {0.125, 0.5, std::numbers::sqrt2 / 2,
                               1.0,   2.5, 8.0};

Conic conicOf(double weight) {
  return {{3, 5}, {80, 120}, {130, -20}, weight, 1.0};
}

double distance(Point a, Point b) {
  return std::sqrt(length_squared_between_points(a, b));
}

long countOf(const TestPath &path, char type) {
  return std::ranges::count(path.cmds, type, &TestPath::Cmd::type);
}

/// Largest distance from a circle to the conics of a path
double distanceToCircle(const TestPath &path, Pt center, double radius) {
  double result = 0;
  Pt from;
  for (const auto &cmd : path.cmds) {
    for (int i = 0; cmd.type == 'W' && i <= 16; ++i) {
      const auto p = pointOn(from, cmd, i / 16.0);
      const double r = std::hypot(p.x - center.x, p.y - center.y);
      result = std::max(result, std::abs(r - radius));
    }
    from = cmd.p;
  }
  return result;
}

TestPath randomConics(Random &random, int count) {
  TestPath path;
  const auto start = random.point();
  path.move_to(start.x, start.y);
  for (int i = 0; i < count; ++i) {
    const auto c = random.point();
    const auto to = i + 1 < count ? random.point() : start;
    path.conic_to(c.x, c.y, to.x, to.y, std::exp2(random.between(-5, 5)));
  }
  path.close();
  return path;
}

}  // namespace

TEST_CASE("[conics] parts have the times of the whole curve") {
  for (const double weight : kWeights) {
    CAPTURE(weight);
    const auto whole = conicOf(weight);
    // Also a part of a part, which does not start with weights of 1
    const auto part = whole.split_between(0.2, 0.9).split_between(0.1, 0.6);
    for (int i = 0; i <= 16; ++i) {
      const double t = i / 16.0;
      const double inWhole = std::lerp(0.2, 0.9, std::lerp(0.1, 0.6, t));
      CHECK(distance(part.value_at(t), whole.value_at(inWhole)) < 1e-9);
      CHECK(distance(part.reversed().value_at(1 - t), part.value_at(t)) < 1e-9);
    }
  }
}

TEST_CASE("[conics] ends are exact") {
  const auto c = conicOf(0.3).split_between(0.1, 0.7);
  CHECK(equals(c.value_at(0), c.p0()));
  CHECK(equals(c.value_at(1), c.pn()));
  const auto [first, second] = c.split_at_half();
  CHECK(equals(first.p0(), c.p0()));
  CHECK(equals(first.pn(), second.p0()));
  CHECK(equals(second.pn(), c.pn()));
}

TEST_CASE("[conics] derivatives and bounds") {
  for (const double weight : kWeights) {
    CAPTURE(weight);
    const auto c = conicOf(weight).split_between(0.05, 0.95);
    const auto box = c.bounds();
    double top = box.top();
    constexpr double kStep = 1e-6;
    for (int i = 1; i < 1000; ++i) {
      const double t = i / 1000.0;
      const auto difference =
          (c.value_at(t + kStep) - c.value_at(t - kStep)) * (0.5 / kStep);
      const auto derivative = c.derivative_at(t);
      REQUIRE(distance(difference, derivative) <
              1e-6 * (1 + std::sqrt(length_squared(derivative))));
      const auto [a, b, d] = c.derivative_coefficients();
      const auto direction = (a * t + b) * t + d;
      REQUIRE(dot_product(direction, derivative) >= 0);
      REQUIRE(std::abs(cross_product(direction, derivative)) <=
              1e-9 * dot_product(direction, derivative));
      const auto pt = c.value_at(t);
      REQUIRE(box.adjusted(-1e-9, -1e-9, 1e-9, 1e-9).contains(pt));
      top = std::max(top, pt.y);
    }
    CHECK(top == doctest::Approx(box.bottom()).epsilon(1e-4));
  }
}

TEST_CASE("[conics] cubics are close at the same times") {
  constexpr double kTolerance = 0.005;
  for (const double weight : kWeights) {
    CAPTURE(weight);
    const auto c = conicOf(weight);
    double last = 0.25;
    auto check = [&](const Bezier3 &cubic, double t0, double t1) {
      CHECK(t0 == last);
      last = t1;
      for (int i = 0; i <= 32; ++i) {
        const double t = i / 32.0;
        const double inConic = (std::lerp(t0, t1, t) - 0.25) / 0.5;
        // Only measured at three times, so a bit more than the tolerance
        REQUIRE(distance(cubic.value_at(t), c.value_at(inConic)) <=
                1.3 * kTolerance);
      }
    };
    // Split those that are monotonic as well, as `EdgeStore` does near others
    auto splitAll = [&](auto &&self, const MonoConic &mono, double t0,
                        double t1) -> void {
      const auto &curve = mono.m_curve;
      CHECK(is_monotonic_when_halved(curve));
      if (const auto cubic = approximate_with_cubic(curve, kTolerance)) {
        CHECK(priv::is_control_polygon_monotonic(*cubic));
        check(*cubic, t0, t1);
        return;
      }
      REQUIRE(mono.m_depth > 0);
      const auto [left, right] = curve.split_at_half();
      const double middle = (t0 + t1) / 2;
      self(self, {left, mono.m_depth - 1}, t0, middle);
      self(self, {right, mono.m_depth - 1}, middle, t1);
    };
    split_to_monotonic(
        c, kTolerance, 0.25, 0.75,
        [&](const MonoConic &mono, double t0, double t1) {
          splitAll(splitAll, mono, t0, t1);
        },
        check);
    CHECK(last == 0.75);
  }
}

TEST_CASE("[conics] followed along other curves") {
  const auto conic = Curve(conicOf(0.6));
  const CurveFollower follower(conic, 0.1);
  for (double t = 0; t < 0.95; t += 0.1) {
    CAPTURE(t);
    // The same shape with other times, and as a cubic
    auto piece = conicOf(0.6).split_between(t, t + 0.1);
    piece.m_w1 *= 2;
    piece.m_w2 *= 4;
    CHECK(follower.follow(Curve(piece), t, true).value() ==
          doctest::Approx(t + 0.1));
    const auto cubic =
        approximate_with_cubic(conicOf(0.6).split_between(t, t + 0.1), 1);
    REQUIRE(cubic);
    CHECK(follower.follow(Curve(*cubic), t, true).value() ==
          doctest::Approx(t + 0.1).epsilon(1e-6));
    const CurveFollower other(Curve(*cubic), 0.1);
    CHECK(other.follow(Curve(piece), 0, true).value() == doctest::Approx(1));
    CHECK(!follower.follow(Curve(piece.reversed()), t + 0.1, true));
    // To the side, as it is still close if it only moves along the curve
    const auto chord = piece.pn() - piece.p0();
    const auto by =
        Point{-chord.y, chord.x} * (0.15 / std::sqrt(length_squared(chord)));
    for (auto *pt : {&piece.m_p0, &piece.m_p1, &piece.m_p2}) {
      *pt = *pt + by;
    }
    CHECK(!follower.follow(Curve(piece), t, true));
  }
}

TEST_CASE("[conics] a circle that is cut stays on the circle") {
  const auto a = conicCircle(100, 100, 50);
  const auto whole = run(a, {}, BooleanOperator::Union);
  CHECK(countOf(whole, 'W') == 4);
  CHECK(whole.cmds.size() == 6);

  const auto b = rect(113, 30, 87, 91);
  for (const auto op : kOperators) {
    const auto result = run(a, b, op);
    CHECK(countOf(result, 'W') > 0);
    CHECK(allClosed(result));
    CHECK(distanceToCircle(result, {100, 100}, 50) < 1e-6);
  }
}

TEST_CASE("[conics] rotated circles are equal") {
  for (const double radius : {1.0, 10.0, 300.0, 10000.0}) {
    for (const int degrees : {1, 30, 45, 77}) {
      CAPTURE(radius);
      CAPTURE(degrees);
      const auto a = conicCircle(0, 0, radius);
      const auto b =
          conicCircle(0, 0, radius, degrees * std::numbers::pi / 180);
      for (const auto &other : {b, reversed(b)}) {
        const auto both = run(a, other, BooleanOperator::Union);
        CHECK(countOf(both, 'M') == 1);
        CHECK(countOf(both, 'W') <= 5);
        CHECK(countOf(both, 'W') + 2 == long(both.cmds.size()));
        CHECK(distanceToCircle(both, {0, 0}, radius) < 1e-6 * radius);
        CHECK(run(a, other, BooleanOperator::Exclusion).cmds.empty());
      }
    }
  }
}

TEST_CASE("[conics] arcs end where they cross, not at the end of their curve") {
  // The other circle is so close that an arc replaces pieces of it until its
  // own end, which is far away from where they cross
  constexpr double kDegree = std::numbers::pi / 180;
  constexpr double kRadius = 15.582669875;
  const Pt center{0.435814308, 0.078830752};
  const auto a = conicCircle(0, 0, kRadius, 13.900108194 * kDegree);
  const auto b =
      conicCircle(center.x, center.y, kRadius, 69.205680158 * kDegree);

  // Two circles of the same size overlap in a lens
  const double half = std::hypot(center.x, center.y) / 2;
  const double lens =
      2 * (kRadius * kRadius * std::acos(half / kRadius) -
           half * std::sqrt(kRadius * kRadius - half * half));
  const double both = 2 * std::numbers::pi * kRadius * kRadius - lens;
  auto areaOf = [&](BooleanOperator op) {
    return std::abs(signed_area(run(a, b, op)));
  };
  CHECK(std::abs(areaOf(BooleanOperator::Union) - both) < 0.2);
  CHECK(std::abs(areaOf(BooleanOperator::Intersection) - lens) < 0.2);
  CHECK(std::abs(areaOf(BooleanOperator::Exclusion) - (both - lens)) < 0.2);
}

TEST_CASE("[conics] same circle as cubics") {
  // Up to 0.027% apart, so only small ones are equal
  const auto result = run(conicCircle(50, 50, 5), circle(50, 50, 5),
                          BooleanOperator::Exclusion);
  CHECK(result.cmds.empty());
  CHECK(worstError(conicCircle(50, 50, 50), circle(50, 50, 50)) == 0);
}

TEST_CASE("[conics][random] results") {
  for (unsigned seed = 0; seed < 150; ++seed) {
    CAPTURE(seed);
    Random random(seed);
    const auto a = randomConics(random, 4);
    const auto b = seed % 3 == 0   ? random.curves(3, true)
                   : seed % 3 == 1 ? random.polygon(5)
                                   : randomConics(random, 3);
    CHECK(worstError(a, b, {}, 1.0) <= 0.2);
  }
}

TEST_CASE("[conics] more than two paths") {
  BooleanOptions opts;
  const auto a = conicCircle(0, 0, 50);
  const auto b = conicCircle(40, 0, 50, 0.4);
  const auto c = conicCircle(20, 30, 50, 0.8);
  TestPath result;
  REQUIRE(boolean_op({&a, &b, &c}, opts, &result) == BooleanStatus::Ok);
  CHECK(countOf(result, 'M') == 1);
  CHECK(countOf(result, 'W') + 2 == long(result.cmds.size()));
  // Cutting the first two again leaves nothing of them
  CHECK(run(a, result, BooleanOperator::AWithoutB).cmds.empty());
  CHECK(run(b, result, BooleanOperator::AWithoutB).cmds.empty());
}

TEST_CASE("[conics] sources") {
  struct Sink : TestPath {
    void source(const SegmentSource &s) override { sources.push_back(s); }
    std::vector<SegmentSource> sources;
  };
  // Weights that are split are included
  for (const double weight : {0.01, 0.7, 5.0, 300.0}) {
    CAPTURE(weight);
    TestPath a;
    a.move_to(0, 0);
    a.conic_to(50, 200, 100, 0, weight);
    a.close();
    const auto b = rect(-10, -10, 45, 300);
    BooleanOptions opts;
    opts.m_operator = BooleanOperator::Exclusion;
    Sink result;
    REQUIRE(boolean_op({&a, &b}, opts, &result) == BooleanStatus::Ok);

    size_t index = 0;
    Pt from;
    int count = 0;
    for (const auto &cmd : result.cmds) {
      if (cmd.type != 'M' && cmd.type != 'Z') {
        const auto &source = result.sources.at(index++);
        if (cmd.type == 'W') {
          ++count;
          CHECK(source.m_path == 0);
          CHECK(source.m_command == 1);
          const auto p0 = pointOn({}, a.cmds[1], source.m_t0);
          const auto p1 = pointOn({}, a.cmds[1], source.m_t1);
          CHECK(std::hypot(p0.x - from.x, p0.y - from.y) < 0.03);
          CHECK(std::hypot(p1.x - cmd.p.x, p1.y - cmd.p.y) < 0.03);
        }
      }
      from = cmd.p;
    }
    CHECK(count >= 2);
  }
}

TEST_CASE("[conics] extreme weights") {
  const auto b = rect(20, 20, 200, 60);
  for (const double weight : {1e-300, 1e-9, 1e-3, 1e3, 1e9, 1e300}) {
    CAPTURE(weight);
    TestPath a;
    a.move_to(0, 0);
    a.conic_to(50, 200, 100, 0, weight);
    a.line_to(50, -50);
    a.close();
    // A line or a corner, up to what can be seen
    const auto corner = weight < 1 ? Pt{50, 0} : Pt{50, 200};
    const auto shape = polygon({{0, 0}, corner, {100, 0}, {50, -50}});
    const bool isExtreme = weight < 1e-6 || weight > 1e6;
    for (const auto op : kOperators) {
      const auto lines = flatten(run(a, b, op), 512);
      const auto expectedLines = flatten(run(shape, b, op));
      for (int x = -4; x < 230; x += 9) {
        for (int y = -55; y < 205; y += 9) {
          const Pt p{x + 0.3, y + 0.4};
          if (!isNear(expectedLines, p, isExtreme ? 0.1 : 8)) {
            REQUIRE(isInside(lines, p) == isInside(expectedLines, p));
          }
        }
      }
    }
  }
}

TEST_CASE("[conics] extreme weights are exact, also for large curves") {
  constexpr double kMax = std::numeric_limits<double>::max();
  for (const double size : {1.0, 1e4, 1e8, 1e11}) {
    for (const double weight : {1e-300, 1e-17, 1e-9, 0.01, 1.0 - 1e-9, 1.0,
                                1.0 + 1e-9, 30.0, 1e9, 1e17, 1e155, kMax}) {
      CAPTURE(size);
      CAPTURE(weight);
      // The part `b` of the control point in a point on the curve is its
      // height. With a and c for the ends, b^2 = 4 w^2 a c, a + b + c = 1, and
      // x = c - a. This is the solution for b.
      auto heightAt = [&](double x) {
        const double v = std::max((1.0 - x) * (1.0 + x), 0.0);
        return v / (1.0 + std::hypot(x, std::sqrt(v) / weight));
      };
      TestPath path;
      path.move_to(-size, 0);
      path.conic_to(0, size, size, 0, weight);
      path.close();

      const auto graph = RawGraph::build_from_source(path);
      double error = 0;
      Point last{-size, 0};
      for (EdgeId id = 0; graph.mayHaveEdge(id); ++id) {
        const auto curve = curve_of(graph, id);
        if (const auto *conic = std::get_if<Conic>(&curve.data())) {
          CHECK(equals(conic->p0(), last));
          last = conic->pn();
          for (int i = 0; i <= 32; ++i) {
            const auto pt = conic->value_at(i / 32.0);
            error =
                std::max(error, std::abs(pt.y / size - heightAt(pt.x / size)));
          }
        }
      }
      CHECK(equals(last, Point{size, 0}));
      CHECK(error < 2e-14);  // Mostly from the limit for weights
    }
  }
}

TEST_CASE("[conics] invalid weights") {
  const auto b = rect(0, 0, 10, 10);
  constexpr double kInf = std::numeric_limits<double>::infinity();
  for (const double weight : {0.0, -1.0, kInf, -kInf, std::nan("")}) {
    CAPTURE(weight);
    TestPath a;
    a.move_to(0, 0);
    a.conic_to(5, 20, 10, 0, weight);
    TestPath result;
    CHECK(boolean_op({&a, &b}, {}, &result) ==
          BooleanStatus::InvalidCoordinate);
    CHECK(result.cmds.empty());
  }
}

TEST_CASE("[conics] back and forth on a line") {
  TestPath a;
  a.move_to(60, 80);
  a.conic_to(20, 100, 100, 60, 0.5);
  a.line_to(100, 100);
  a.close();
  const auto result = run(a, {}, BooleanOperator::Union);
  CHECK(countOf(result, 'W') == 0);
  CHECK(countOf(result, 'M') == 1);
}

TEST_CASE("[conics] queries") {
  const auto path = conicCircle(30, -20, 50, 0.3);
  CHECK(signed_area(path) ==
        doctest::Approx(2500 * std::numbers::pi).epsilon(1e-12));
  CHECK(signed_area(reversed(path)) ==
        doctest::Approx(-2500 * std::numbers::pi).epsilon(1e-12));
  const auto box = bounds(path).value();
  CHECK(box.m_left == doctest::Approx(-20));
  CHECK(box.m_top == doctest::Approx(-70));
  CHECK(box.m_right == doctest::Approx(80));
  CHECK(box.m_bottom == doctest::Approx(30));
  for (int i = 0; i < 360; ++i) {
    const double angle = i * std::numbers::pi / 180;
    CHECK(contains(path, 30 + 49.999 * std::cos(angle),
                   -20 + 49.999 * std::sin(angle)));
    CHECK(!contains(path, 30 + 50.001 * std::cos(angle),
                    -20 + 50.001 * std::sin(angle)));
  }

  // Both formulas, and where they meet
  for (const double weight :
       {0.01, 0.9998, 0.99995, 1.0, 1.00005, 1.0002, 50.0}) {
    CAPTURE(weight);
    TestPath a;
    a.move_to(0, 0);
    a.conic_to(50, 200, 100, 0, weight);
    a.close();
    double area = 0;
    for (const auto &[p, q] : flatten(a, 20000)) {
      area += (p.x * q.y - p.y * q.x) / 2;
    }
    CHECK(signed_area(a) == doctest::Approx(area).epsilon(1e-5));
  }
}

TEST_CASE("[conics] clip lines") {
  TestPath arc;
  arc.move_to(50, 0);
  arc.conic_to(50, 50, 0, 50, std::numbers::sqrt2 / 2);
  TestPath result;
  REQUIRE(clip_lines(arc, rect(20, 10, 100, 100), ClipSide::Inside, {},
                     &result) == BooleanStatus::Ok);
  CHECK(countOf(result, 'W') == 1);
  CHECK(result.cmds.size() == 2);
  CHECK(distanceToCircle(result, {0, 0}, 50) < 0.02);
}
