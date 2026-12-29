// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#include "fl_edge_store.h"
#include "fl_path_graph_storage.h"
#include "fl_path_simplify.h"
#include "fl_vertex_index.h"
#include "test_path.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <utility>
#include <vector>

using namespace flbool;
using namespace flbool::test;

namespace {

constexpr double kPrecision = 100;
constexpr double kSimplifyTolerance = 0.01;
constexpr double kSplitQuadTolerance = 1;
constexpr double kFlattenTolerance = 0.5;  ///< In pixels

/// Path ids are the order in `paths`
EdgeStore makeStore(std::initializer_list<TestPath> paths) {
  PathStoreContainer container;
  std::vector<SubSegRef> segments;
  Level1StoreBuilder builder(kPrecision, container, segments);
  int id = 0;
  for (const auto &path : paths) {
    builder.simplify_graph_to_store(id++, RawGraph::build_from_source(path),
                                    kSimplifyTolerance, kSplitQuadTolerance,
                                    CurveSplits());
  }
  EdgeStore store(std::move(container), std::move(segments));
  return store;
}

double distance(Point a, Point b) {
  return std::hypot(a.x - b.x, a.y - b.y);
}

/// Checks that `cookie` leads to the part of the original curve
/// that `segment` came from
void checkCookie(const EdgeStore &store,
                 const PathCookie &cookie,
                 const Segment &segment) {
  const auto *original = store.curve_at(cookie);
  REQUIRE(original);
  const auto &range = cookie.m_time_range;
  CHECK(range.t0 < range.t1);

  // The simplified curve may be off by the tolerance, everywhere but at the
  // ends
  const auto part = original->m_curve.split_between(range.t0, range.t1);
  const auto cubic = part.to_cubic();
  const double maxDistance = kSimplifyTolerance + 1e-9;
  CHECK(distance(cubic.p0(), segment.p0() / kPrecision) <= maxDistance);
  CHECK(distance(cubic.pn(), segment.pn() / kPrecision) <= maxDistance);
}

}  // namespace

TEST_CASE("[edge_store] lines are stored as they are") {
  auto store = makeStore({rect(30, 30, 60, 30), rect(0, 0, 10, 10)});
  const auto &segments = store.level1_segments();
  REQUIRE(segments.size() == 8);
  for (size_t i = 0; i < segments.size(); ++i) {
    CAPTURE(i);
    CHECK(segments[i].mSegment.is_line());
    CHECK(segments[i].mCookie.m_path_id == int(i / 4));
    CHECK(segments[i].mCookie.m_curve_index == int(i % 4));
    checkCookie(store, segments[i].mCookie, segments[i].mSegment.segment());
    CHECK(store.is_line(store.pieces()[i]));
    CHECK(!store.split_piece(int(i), kFlattenTolerance));
  }

  // On the grid, and every corner once
  CHECK(store.chain_count() == 8);
  store.create_parts();
  store.add_endpoints();
  store.sort_and_prune_pixels();
  CHECK(store.pixel_set().m_pins.size() == 8);
  CHECK(store.pixel_set().m_magnets.empty());

  CHECK(store.curve_at({0, 3}));
  CHECK(!store.curve_at({0, 4}));
  CHECK(!store.curve_at({0, -1}));
  CHECK(!store.curve_at({2, 0}));
}

TEST_CASE("[edge_store] curves stay within the deviation of their pieces") {
  TestPath curves;
  curves.move_to(0, 0);
  curves.cubic_to(30, 1, 40, 15, 45, 60);    // Both control points on one side
  curves.cubic_to(80, 62, 50, 99, 90, 100);  // On different sides
  curves.quad_to(90, 180, 200, 190);
  curves.line_to(0, 300);
  curves.close();
  auto store = makeStore({curves, circle(50, 50, 30)});

  auto check = [&](auto &&self, int index) -> void {
    const auto piece = store.pieces()[size_t(index)];
    const double deviation = store.max_deviation(piece);
    CAPTURE(index);
    CHECK((deviation == 0.0) == store.is_line(piece));

    const auto cookie = store.cookie_of(piece);
    const auto cubic =
        store.curve_at(cookie)
            ->m_curve
            .split_between(cookie.m_time_range.t0, cookie.m_time_range.t1)
            .to_cubic();
    double furthest = 0;
    for (int i = 0; i <= 32; ++i) {
      furthest = std::max(furthest, std::sqrt(distance_squared_to_segment(
                                        cubic.value_at(i / 32.0) * kPrecision,
                                        piece.m_p0, piece.m_pn)));
    }
    // Quads are off by the simplify tolerance, and lines by the other one too
    const double error = 1.2 * kSimplifyTolerance * kPrecision;
    CHECK(furthest <=
          deviation + error + (store.is_line(piece) ? kFlattenTolerance : 0));
    // Not much larger either, or it would be of no use. The control point of a
    // quad can be up to three times as far away as its curve.
    CHECK(deviation <= 3 * (furthest + error));

    if (store.split_piece(index, kFlattenTolerance)) {
      const int halves = store.pieces()[size_t(index)].m_halves;
      self(self, halves);
      self(self, halves + 1);
    }
  };
  for (int chain = 0; chain < int(store.chain_count()); ++chain) {
    check(check, chain);
  }
}

TEST_CASE("[edge_store] curves are chains, and flattened on demand") {
  auto store = makeStore({circle(50, 50, 30)});
  // It turns back at the ends of its four curves
  const size_t count = store.chain_count();
  REQUIRE(count == 4);
  // They stay whole until they are split
  REQUIRE(store.level1_segments().size() == count);

  for (int chain = 0; chain < int(count); ++chain) {
    CAPTURE(chain);
    const auto whole = store.pieces()[size_t(chain)];
    CHECK(!store.is_line(whole));
    checkCookie(store, store.cookie_of(whole), {whole.m_p0, whole.m_pn});

    // Chains continue each other, all around the circle
    const auto &next = store.pieces()[(size_t(chain) + 1) % count];
    CHECK(distance(whole.m_pn, next.m_p0) < 1e-6);

    // Split it until only lines are left
    int lines = 0;
    auto splitAll = [&](auto &&self, int index) -> void {
      if (!store.split_piece(index, kFlattenTolerance)) {
        CHECK(store.is_line(store.pieces()[size_t(index)]));
        ++lines;
        return;
      }
      const int halves = store.pieces()[size_t(index)].m_halves;
      const auto size = store.pieces().size();
      CHECK(store.split_piece(index, kFlattenTolerance));  // Only once
      CHECK(store.pieces()[size_t(index)].m_halves == halves);
      CHECK(store.pieces().size() == size);
      self(self, halves);
      self(self, halves + 1);
    };
    splitAll(splitAll, chain);

    int parts = 0;
    Point at = whole.m_p0;
    double t = 0;
    store.visit_pieces(chain, [&](const Piece &part, int) {
      ++parts;
      CHECK(equals(part.m_p0, at));
      const auto cookie = store.cookie_of(part);
      CHECK(cookie.m_time_range.t0 == doctest::Approx(t));
      checkCookie(store, cookie, {part.m_p0, part.m_pn});

      // The line is as close to the curve as the tolerances say
      const auto curve = store.curve_at(cookie)->m_curve.split_between(
          cookie.m_time_range.t0, cookie.m_time_range.t1);
      const auto middle = curve.to_cubic().value_at(0.5) * kPrecision;
      CHECK(std::sqrt(
                distance_squared_to_segment(middle, part.m_p0, part.m_pn)) <=
            kFlattenTolerance + 1.2 * kSimplifyTolerance * kPrecision);
      at = part.m_pn;
      t = cookie.m_time_range.t1;
    });
    CHECK(parts == lines);
    CHECK(equals(at, whole.m_pn));
    CHECK(t == doctest::Approx(1));
  }
}

TEST_CASE("[edge_store] cubics are close to their quads") {
  Random random(1);
  for (int i = 0; i < 200; ++i) {
    CAPTURE(i);
    const auto at = [&] {
      const auto pt = random.point();
      return Point(pt.x, pt.y);
    };
    const Point p0 = at(), p1 = at(), p2 = at(), p3 = at();
    const Bezier3 cubic{p0, p1, p2, p3};
    std::vector<CoordsWithT> quads{CoordsWithT::move_to(p0, 0.0)};
    std::vector<CoordsWithT> buffer;
    auto addQuads = [&] {
      quads.insert(quads.end(), buffer.begin() + 1, buffer.end());
    };
    // Split it until only quads are left, as `EdgeStore` does near others
    auto splitAll = [&](auto &&self, const MonoCubic &mono, double t0,
                        double t1) -> void {
      const double midT = (t0 + t1) / 2;
      if (mono.m_depth > 0) {
        const auto [left, right] = mono.m_curve.split_at_half();
        self(self, {left, mono.m_depth - 1}, t0, midT);
        self(self, {right, mono.m_depth - 1}, midT, t1);
        return;
      }
      const auto [quad0, quad1] =
          priv::approximate_with_two_quads(mono.m_curve);
      quads.push_back(CoordsWithT::quad_to(quad0.p1(), quad0.pn(), midT));
      quads.push_back(CoordsWithT::quad_to(quad1.p1(), quad1.pn(), t1));
    };
    split_to_monotonic(
        cubic, kSimplifyTolerance, 0.0, 1.0, buffer,
        [&](const MonoCubic &mono, double t0, double t1) {
          splitAll(splitAll, mono, t0, t1);
        },
        addQuads);

    double maxError = 0;
    for (size_t k = 1; k < quads.size(); ++k) {
      const Bezier2 quad(quads[k - 1].pn(), quads[k].c0(), quads[k].pn());
      const double t0 = quads[k - 1].m_t;
      const double t1 = quads[k].m_t;
      CHECK(t0 < t1);
      for (const double t : {1.0 / 3, 0.5, 2.0 / 3}) {
        maxError = std::max(
            maxError,
            distance(quad.value_at(t), cubic.value_at(std::lerp(t0, t1, t))));
      }
    }
    // See `split_to_monotonic`. With half as many quads it would be 8 times
    // as large.
    CHECK(maxError <= 1.19 * kSimplifyTolerance);
    CHECK(maxError > kSimplifyTolerance / 16);
  }
}

TEST_CASE("[edge_store] only cubics that go in one direction stay whole") {
  TestPath path;
  path.move_to(0, 0);
  path.cubic_to(10, 0, 30, 20, 40, 50);  // Whole
  path.cubic_to(90, 80, -10, 90, 0, 0);  // Turns back
  path.close();
  auto store = makeStore({path});

  int cubics = 0;
  int quads = 0;
  for (const auto &[segment, cookie] : store.level1_segments()) {
    REQUIRE(!segment.is_line());
    cubics += segment.as_monotonic_cubic() != nullptr;
    quads += segment.as_monotonic_quad() != nullptr;
    checkCookie(store, cookie, segment.segment());
    if (cookie.m_curve_index == 0) {
      CHECK(segment.as_monotonic_cubic());
      CHECK(cookie.m_time_range.t0 == 0.0);
      CHECK(cookie.m_time_range.t1 == 1.0);
    }
  }
  CHECK(cubics > 1);
  CHECK(quads > 0);  // Around the points where it turns

  // Splitting one keeps its ends, and both halves meet
  const auto whole = store.pieces()[0];
  REQUIRE(store.split_piece(0, kFlattenTolerance));
  const int halves = store.pieces()[0].m_halves;
  const auto &first = store.pieces()[size_t(halves)];
  const auto &second = store.pieces()[size_t(halves) + 1];
  CHECK(equals(first.m_p0, whole.m_p0));
  CHECK(equals(first.m_pn, second.m_p0));
  CHECK(equals(second.m_pn, whole.m_pn));
  CHECK(store.cookie_of(first).m_time_range.t1 == 0.5);
  CHECK(store.cookie_of(second).m_time_range.t0 == 0.5);
}
