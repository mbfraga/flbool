// Copyright (C) 2026 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

/// Checks what the sweep relies on: rounded segments only touch at endpoints.
/// If they do not, the result can have wrong slivers and open figures. That is
/// too small for the sampling in `boolean_op_winding.t.cc`, which also skips
/// points near edges.

#include "flbool/fl_boolean_op.h"

#include "fl_edge_store.h"
#include "fl_path_graph_storage.h"
#include "fl_stable_snap_round.h"
#include "fl_vertex_index.h"
#include "test_path.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <random>
#include <vector>

using namespace flbool;

namespace {

/// One closed figure of lines, or of quads if every other point is a control
/// point
struct Figure : IPathSource {
  Figure(std::vector<Point> points, bool useQuads = false)
      : pts(std::move(points)), quads(useQuads) {}

  void stream_to(IPathSink &sink) const override {
    sink.move_to(pts[0].x, pts[0].y);
    if (quads) {
      for (size_t i = 1; i < pts.size(); i += 2) {
        const auto &to = pts[(i + 1) % pts.size()];
        sink.quad_to(pts[i].x, pts[i].y, to.x, to.y);
      }
    } else {
      for (size_t i = 1; i < pts.size(); ++i) {
        sink.line_to(pts[i].x, pts[i].y);
      }
    }
    sink.close();
  }

  std::vector<Point> pts;
  bool quads;
};

/// Counts figures that do not end where they started
struct OpenFigureCounter : IPathSink {
  void move_to(double x, double y) override {
    finish();
    start = last = {x, y};
  }
  void line_to(double x, double y) override { last = {x, y}; }
  void quad_to(double, double, double x, double y) override { last = {x, y}; }
  void cubic_to(double, double, double, double, double x, double y) override {
    last = {x, y};
  }
  void conic_to(double, double, double x, double y, double) override {
    last = {x, y};
  }
  void close() override {}
  void finish() {
    if (!epsilon_equals(start, last)) {
      ++count;
    }
    start = last;
  }

  Point start;
  Point last;
  int count = 0;
};

/// All tests use a grid of 1, so rounded coordinates are integers and the
/// signed areas are exact
BooleanOptions unitGrid() {
  BooleanOptions opts;
  opts.m_snap_round_tolerance = 1.0;
  return opts;
}

/// With all curves split where that is necessary
EdgeStore intersected(const IPathSource &a, const IPathSource &b) {
  const auto opts = unitGrid();
  PathStoreContainer container;
  std::vector<SubSegRef> lvl1;
  Level1StoreBuilder builder(1.0, container, lvl1);
  builder.simplify_graph_to_store(0, RawGraph::build_from_source(a),
                                  opts.m_simplify_tolerance,
                                  opts.m_split_quad_tolerance, CurveSplits());
  builder.simplify_graph_to_store(1, RawGraph::build_from_source(b),
                                  opts.m_simplify_tolerance,
                                  opts.m_split_quad_tolerance, CurveSplits());
  EdgeStore store(std::move(container), std::move(lvl1));
  StableSnapRound::run_partial(store, opts);
  return store;
}

std::vector<Segment> roundedSegments(const Figure &a, const Figure &b) {
  const auto store = intersected(a, b);
  std::vector<Segment> out;
  for (const auto &ev : StableSnapRound::create_sweep_event_queue(store, 1.0)) {
    if (ev.m_left) {
      out.push_back(ev.m_segment);
    }
  }
  return out;
}

/// Whether two segments cross
bool doCross(const Segment &s, const Segment &t) {
  return signed_area(s.p0(), s.pn(), t.p0()) *
                 signed_area(s.p0(), s.pn(), t.pn()) <
             0 &&
         signed_area(t.p0(), t.pn(), s.p0()) *
                 signed_area(t.p0(), t.pn(), s.pn()) <
             0;
}

double distanceBetween(const Segment &s, const Segment &t) {
  if (doCross(s, t)) {
    return 0;
  }
  return std::sqrt(
      std::min({distance_squared_to_segment(s.p0(), t.p0(), t.pn()),
                distance_squared_to_segment(s.pn(), t.p0(), t.pn()),
                distance_squared_to_segment(t.p0(), s.p0(), s.pn()),
                distance_squared_to_segment(t.pn(), s.p0(), s.pn())}));
}

/// Even-odd
bool isInside(const std::vector<Point> &polygon, const Point &pt) {
  bool inside = false;
  for (size_t i = 0, j = polygon.size() - 1; i < polygon.size(); j = i++) {
    const auto &a = polygon[i];
    const auto &b = polygon[j];
    if ((a.y > pt.y) != (b.y > pt.y) &&
        pt.x < a.x + (b.x - a.x) * (pt.y - a.y) / (b.y - a.y)) {
      inside = !inside;
    }
  }
  return inside;
}

/// Points on the part of a curve that a line replaces
std::vector<Point> curvePoints(const EdgeStore &store, const Part &part) {
  constexpr int kSteps = 128;
  const auto cookie = store.cookie_of(part);
  const auto curve = store.curve_at(cookie)->m_curve.split_between(
      cookie.m_time_range.t0, cookie.m_time_range.t1);
  const auto cubic = curve.to_cubic();
  std::vector<Point> points{part.m_p0};
  for (int i = 1; i < kSteps; ++i) {
    points.push_back(cubic.value_at(double(i) / kSteps));
  }
  points.push_back(part.m_pn);
  return points;
}

/// Both go in one direction, so their ends are the bounds
bool doBoundsOverlap(const Part &a, const Part &b) {
  auto overlap = [](double a0, double a1, double b0, double b1) {
    return std::max(a0, a1) >= std::min(b0, b1) &&
           std::max(b0, b1) >= std::min(a0, a1);
  };
  return overlap(a.m_p0.x, a.m_pn.x, b.m_p0.x, b.m_pn.x) &&
         overlap(a.m_p0.y, a.m_pn.y, b.m_p0.y, b.m_pn.y);
}

/// Number of mistakes where lines replace more of a curve than flattening does.
///
/// Such a line may not be close to other lines. Those may have been moved away
/// from their curve as well, so these are compared with each other: they may
/// not cross either. The ends of chains never move, so they may not be between
/// a line and its curve.
///
/// The next chain of the same path is always close, but no other point of it
/// may be.
int badParts(const EdgeStore &store) {
  const int count = int(store.chain_count());
  int bad = 0;
  for (int i = 0; i < count; ++i) {
    const auto &chain = store.pieces()[size_t(i)];
    for (const auto &part : store.parts_of(i)) {
      if (part.m_first_piece == part.m_last_piece &&
          store.is_line(store.pieces()[size_t(part.m_first_piece)])) {
        continue;
      }
      const Segment line(part.m_p0, part.m_pn);
      const auto curve = curvePoints(store, part);

      for (int j = 0; j < count; ++j) {
        if (i == j) {
          continue;  // A chain never turns back
        }
        const auto &other = store.pieces()[size_t(j)];
        const bool isSamePath = store.paths_of(i) == store.paths_of(j);
        auto isShared = [&](const Point &pt) {
          return isSamePath && (equals(round(pt), round(chain.m_p0)) ||
                                equals(round(pt), round(chain.m_pn)));
        };
        const bool isNext =
            isSamePath &&
            (equals(chain.m_p0, other.m_pn) || equals(chain.m_pn, other.m_p0) ||
             equals(chain.m_p0, other.m_p0) || equals(chain.m_pn, other.m_pn));
        for (const auto &pt : {other.m_p0, other.m_pn}) {
          bad += !isShared(pt) && isInside(curve, pt);
        }

        for (const auto &otherPart : store.parts_of(j)) {
          const Segment otherLine(otherPart.m_p0, otherPart.m_pn);
          if (isNext) {
            for (const auto &pt : {otherPart.m_p0, otherPart.m_pn}) {
              bad += !isShared(pt) && distanceBetween(line, {pt, pt}) < 1.0;
            }
            continue;
          }
          bad += distanceBetween(line, otherLine) < (isSamePath ? 1.0 : 5.0);

          if (doBoundsOverlap(part, otherPart)) {
            const auto otherCurve = curvePoints(store, otherPart);
            for (size_t k = 0; k + 1 < curve.size(); ++k) {
              for (size_t m = 0; m + 1 < otherCurve.size(); ++m) {
                bad += doCross({curve[k], curve[k + 1]},
                               {otherCurve[m], otherCurve[m + 1]});
              }
            }
          }
        }
      }
    }
  }
  return bad;
}

/// Number of segment pairs that cross, or touch other than at endpoints
int badContacts(const std::vector<Segment> &segments) {
  auto isOn = [](const Segment &s, const Point &p) {
    return signed_area(s.p0(), s.pn(), p) == 0 &&
           (p.x - s.p0().x) * (p.x - s.pn().x) +
                   (p.y - s.p0().y) * (p.y - s.pn().y) <
               0;
  };

  int count = 0;
  for (size_t i = 0; i < segments.size(); ++i) {
    for (size_t j = i + 1; j < segments.size(); ++j) {
      const auto &s = segments[i];
      const auto &t = segments[j];
      if (doCross(s, t) || isOn(s, t.p0()) || isOn(s, t.pn()) ||
          isOn(t, s.p0()) || isOn(t, s.pn())) {
        ++count;
      }
    }
  }
  return count;
}

int openFigures(const Figure &a, const Figure &b) {
  int count = 0;
  for (auto op : {BooleanOperator::Union, BooleanOperator::Intersection,
                  BooleanOperator::Exclusion, BooleanOperator::AWithoutB,
                  BooleanOperator::BWithoutA}) {
    auto opts = unitGrid();
    opts.m_operator = op;
    OpenFigureCounter counter;
    REQUIRE(boolean_op({&a, &b}, opts, &counter) == BooleanStatus::Ok);
    counter.finish();
    count += counter.count;
  }
  return count;
}

/// Points are within `size` and on multiples of `step`
Figure randomFigure(std::mt19937 &rng,
                    int count,
                    double size,
                    double step,
                    bool quads = false) {
  auto coord = [&] {
    // Raw engine output, as distributions differ between standard libraries
    const double unit = double(rng()) / double(std::mt19937::max());
    return std::round(unit * size / step) * step;
  };
  std::vector<Point> pts;
  for (int i = 0; i < count; ++i) {
    const double x = coord();
    const double y = coord();
    pts.push_back({x, y});
  }
  return {pts, quads};
}

void checkRandomPairs(int count,
                      double size,
                      double step,
                      unsigned pairs,
                      bool quads = false) {
  for (unsigned seed = 1; seed <= pairs; ++seed) {
    CAPTURE(seed);
    std::mt19937 rng(seed);
    const auto a = randomFigure(rng, count, size, step, quads);
    const auto b = randomFigure(rng, count, size, step, quads);
    CHECK(badContacts(roundedSegments(a, b)) == 0);
    CHECK(openFigures(a, b) == 0);
  }
}

}  // namespace

TEST_CASE("[snapround][segments] edges through the corner of four pixels") {
  auto check = [](const std::vector<Point> &a, const std::vector<Point> &b) {
    CHECK(badContacts(roundedSegments(a, b)) == 0);
    CHECK(openFigures(a, b) == 0);
  };
  check({{8, 1}, {8, 9}, {6, 2}, {5, 10}}, {{10, 2}, {6, 5}, {7, 6}, {4, 6}});
  check({{6, 12}, {0, 2}, {9, 8}, {5, 4}}, {{11, 5}, {12, 2}, {6, 8}, {3, 7}});
  check({{12, 0}, {1, 7}, {8, 0}, {5, 7}, {5, 7}},
        {{8, 8}, {4, 13}, {11, 7}, {14, 3}, {1, 6}});
}

TEST_CASE("[snapround][segments] crowded polygons on the grid") {
  checkRandomPairs(20, 30, 1, 150);
}

TEST_CASE("[snapround][segments] crowded polygons off the grid") {
  checkRandomPairs(20, 30, 0.1, 150);
}

TEST_CASE("[snapround][segments] crowded quads") {
  checkRandomPairs(6, 30, 1, 100, true);
}

TEST_CASE("[snapround][segments] quads and axis-aligned lines") {
  // The bounds of these lines are empty, but they still intersect
  for (unsigned seed = 1; seed <= 100; ++seed) {
    CAPTURE(seed);
    std::mt19937 rng(seed);
    const auto quads = randomFigure(rng, 6, 30, 1, true);
    const auto corners = randomFigure(rng, 2, 30, 1).pts;
    const Figure rect({corners[0],
                       {corners[1].x, corners[0].y},
                       corners[1],
                       {corners[0].x, corners[1].y}});
    CHECK(badContacts(roundedSegments(quads, rect)) == 0);
    CHECK(openFigures(quads, rect) == 0);
  }
}

TEST_CASE("[snapround][segments] a line along very many short ones") {
  // They do not cross, so only the vertices tell where to split the long line
  constexpr int kCount = 500;
  for (const double slope : {0.0, 1.0, -0.5, 0.3}) {
    CAPTURE(slope);
    auto at = [slope](double x, double y) {
      return Point(x, std::round(slope * x) + y);
    };
    std::vector<Point> points;
    for (int i = 0; i <= kCount; ++i) {
      points.push_back(at(4 * i, 0));
    }
    points.push_back(at(4 * kCount, 20));
    points.push_back(at(0, 20));

    const double start = -10;
    const double end = 4 * kCount + 10;
    const Figure line({at(start, 0), at(end, 0), at(end, -30), at(start, -30)});
    CHECK(badContacts(roundedSegments(Figure(points), line)) == 0);
    CHECK(openFigures(Figure(points), line) == 0);
  }
}

TEST_CASE("[snapround][segments] straightened curves are far from the rest") {
  for (const double size : {30.0, 300.0, 30000.0}) {
    for (unsigned seed = 1; seed <= 100; ++seed) {
      CAPTURE(size);
      CAPTURE(seed);
      std::mt19937 rng(seed);
      const auto a = randomFigure(rng, 6, size, size / 1000, true);
      const auto b = randomFigure(rng, 6, size, size / 1000, seed % 2 == 0);
      CHECK(badParts(intersected(a, b)) == 0);
    }
  }
}

TEST_CASE("[snapround][segments] nothing gets between a curve and its line") {
  const double radius = 10000;
  const auto circle = test::circle(0, 0, radius);
  for (const double offset : {-300, -100, -30, -10, 10, 30}) {
    for (int degrees = 3; degrees < 360; degrees += 7) {
      CAPTURE(offset);
      CAPTURE(degrees);
      const double angle = degrees * std::numbers::pi / 180;
      const double x = (radius + offset) * std::cos(angle);
      const double y = (radius + offset) * std::sin(angle);
      const auto small =
          test::polygon({{x, y}, {x + 3, y}, {x + 3, y + 3}, {x, y + 3}});
      CHECK(badParts(intersected(circle, small)) == 0);
      CHECK(badParts(intersected(small, circle)) == 0);
    }
  }
}

TEST_CASE("[snapround][segments] curves are only flattened where necessary") {
  auto countParts = [](const EdgeStore &store) {
    size_t count = 0;
    for (int i = 0; i < int(store.chain_count()); ++i) {
      count += store.parts_of(i).size();
    }
    return count;
  };
  const auto circleA = test::circle(0, 0, 10000);

  SUBCASE("not at all if nothing is close") {
    // Also not where the curves of a circle meet
    CHECK(countParts(intersected(circleA, test::circle(30000, 0, 10000))) == 8);
    CHECK(countParts(intersected(circleA, test::circle(0, 0, 9000))) < 40);
  }
  SUBCASE("only close to where a diagonal line crosses") {
    const auto line =
        test::polygon({{-9000, -20000}, {20000, 9000}, {20000, -20000}});
    CHECK(countParts(intersected(circleA, line)) < 20);
  }
  SUBCASE("only at both crossings of two circles") {
    // One line at each for both, and what is before and after it
    CHECK(countParts(intersected(circleA, test::circle(5000, 2000, 10000))) <
          30);
    CHECK(countParts(intersected(circleA, test::circle(10000, 10000, 10000))) <
          20);
  }
  SUBCASE("everywhere if another path is almost the same") {
    // There may be slivers, which are found by comparing points
    const auto store = intersected(circleA, test::circle(0, 0, 10003));
    for (int i = 0; i < int(store.chain_count()); ++i) {
      for (const auto &part : store.parts_of(i)) {
        CHECK(part.m_first_piece == part.m_last_piece);
        CHECK(store.is_line(store.pieces()[size_t(part.m_first_piece)]));
      }
    }
  }
}
