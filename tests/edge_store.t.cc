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
                                    VertexIndex());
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
  store.add_endpoints();
  store.sort_and_prune_pixels();
  CHECK(store.pixel_set().m_pins.size() == 8);
  CHECK(store.pixel_set().m_magnets.empty());

  CHECK(store.curve_at({0, 3}));
  CHECK(!store.curve_at({0, 4}));
  CHECK(!store.curve_at({0, -1}));
  CHECK(!store.curve_at({2, 0}));
}

TEST_CASE("[edge_store] curves are chains, and flattened on demand") {
  auto store = makeStore({circle(50, 50, 30)});
  // It turns back at the ends of its four curves
  const size_t count = store.chain_count();
  REQUIRE(count == 4);
  REQUIRE(store.level1_segments().size() > count);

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
    store.visit_parts(chain, [&](const Piece &part) {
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
    std::vector<CoordsWithT> quads;
    simplify_to_monotonic(cubic, kSimplifyTolerance, quads, 0.0, 1.0);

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
    // See `simplify_to_monotonic`. With half as many quads it would be 8 times
    // as large.
    CHECK(maxError <= 1.19 * kSimplifyTolerance);
    CHECK(maxError > kSimplifyTolerance / 16);
  }
}
