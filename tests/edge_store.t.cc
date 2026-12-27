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
  store.sort_and_prune_pixels();
  return store;
}

double distance(Point a, Point b) {
  return std::hypot(a.x - b.x, a.y - b.y);
}

/// Checks that the cookie of `segment` leads to the part of the original curve
/// that it came from
void checkCookie(const EdgeStore &store, const SubSegRef &segment) {
  const auto &cookie = segment.mCookie;
  const auto *original = store.curve_at(cookie);
  REQUIRE(original);
  const auto range = store.time_range_at(cookie);
  REQUIRE(range);
  CHECK(range->t0 < range->t1);

  // The simplified curve may be off by the tolerance, everywhere but at the
  // ends
  const auto part = original->m_curve.split_between(range->t0, range->t1);
  const auto cubic = part.to_cubic();
  const double maxDistance = kSimplifyTolerance + 1e-9;
  CHECK(distance(cubic.p0(), segment.mSegment.p0() / kPrecision) <=
        maxDistance);
  CHECK(distance(cubic.pn(), segment.mSegment.pn() / kPrecision) <=
        maxDistance);
}

}  // namespace

TEST_CASE("[edge_store] lines are stored as they are") {
  const auto store = makeStore({rect(30, 30, 60, 30), rect(0, 0, 10, 10)});
  const auto &segments = store.level1_segments();
  REQUIRE(segments.size() == 8);
  for (size_t i = 0; i < segments.size(); ++i) {
    CAPTURE(i);
    CHECK(segments[i].mSegment.is_line());
    CHECK(segments[i].mCookie.m_path_id == int(i / 4));
    CHECK(segments[i].mCookie.m_curve_index == int(i % 4));
    checkCookie(store, segments[i]);
  }

  // On the grid, and every corner once
  CHECK(store.pixel_set().m_pins.size() == 8);
  CHECK(store.pixel_set().m_magnets.empty());

  CHECK(store.curve_at({0, 3}));
  CHECK(!store.curve_at({0, 4}));
  CHECK(!store.curve_at({0, -1}));
  CHECK(!store.curve_at({2, 0}));
}

TEST_CASE("[edge_store] curves are split, and then flattened on demand") {
  auto store = makeStore({circle(50, 50, 30)});
  const size_t count = store.level1_segments().size();
  REQUIRE(count >= 4);

  for (size_t i = 0; i < count; ++i) {
    CAPTURE(i);
    const auto quad = store.level1_segments()[i];
    REQUIRE(!quad.mSegment.is_line());
    CHECK(store.lines_at(i).empty());
    checkCookie(store, quad);

    // Pieces continue each other, all around the circle
    const auto &next = store.level1_segments()[(i + 1) % count];
    CHECK(distance(quad.mSegment.pn(), next.mSegment.p0()) < 1e-6);

    store.flatten_at(i, kFlattenTolerance);
    const auto lines = store.lines_at(i);
    REQUIRE(!lines.empty());

    Point at = quad.mSegment.p0();
    for (const auto &line : lines) {
      CHECK(line.mSegment.is_line());
      CHECK(distance(line.mSegment.p0(), at) < 1e-6);
      checkCookie(store, line);
      at = line.mSegment.pn();
    }
    CHECK(distance(at, quad.mSegment.pn()) < 1e-6);

    // Only once
    store.flatten_at(i, kFlattenTolerance);
    CHECK(store.lines_at(i).data() == lines.data());
    CHECK(store.lines_at(i).size() == lines.size());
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
