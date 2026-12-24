// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#include "fl_edge_store.h"
#include "fl_path_graph_storage.h"
#include "test_path.h"

#include <doctest/doctest.h>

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
constexpr double kFlattenTolerance = 0.5; ///< In pixels

/// Path ids are the order in `paths`
EdgeStore makeStore(std::initializer_list<TestPath> paths) {
  PathStoreContainer container;
  std::vector<SubSegRef> segments;
  Level1StoreBuilder builder(kPrecision, container, segments);
  int id = 0;
  for (const auto &path : paths) {
    builder.simplify_graph_to_store(id++, RawGraph::build_from_source(path),
                                    kSimplifyTolerance, kSplitQuadTolerance);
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
  const auto *curve =
      store.curve_data_at(cookie.m_path_id, cookie.m_curve_index);
  REQUIRE(curve);
  const auto range =
      curve->time_range_at(cookie.m_split_index, cookie.m_time_range);
  REQUIRE(range);
  CHECK(range->t0 < range->t1);

  // The simplified curve may be off by the tolerance, everywhere but at the ends
  const auto part = curve->m_curve.split_between(range->t0, range->t1);
  const auto cubic = part.to_cubic();
  const double maxDistance = kSimplifyTolerance + 1e-9;
  CHECK(distance(cubic.p0(), segment.mSegment.p0() / kPrecision) <=
        maxDistance);
  CHECK(distance(cubic.pn(), segment.mSegment.pn() / kPrecision) <=
        maxDistance);
}

} // namespace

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

  CHECK(store.curve_data_at(0, 3));
  CHECK(!store.curve_data_at(0, 4));
  CHECK(!store.curve_data_at(0, -1));
  CHECK(!store.curve_data_at(2, 0));
}

TEST_CASE("[edge_store] curves are split, and then flattened on demand") {
  auto store = makeStore({circle(50, 50, 30)});
  const size_t count = store.level1_segments().size();
  REQUIRE(count >= 4);

  size_t lineCount = 0;
  for (size_t i = 0; i < count; ++i) {
    CAPTURE(i);
    const auto quad = store.level1_segments()[i];
    REQUIRE(!quad.mSegment.is_line());
    CHECK(quad.mInterval.is_empty());
    checkCookie(store, quad);

    // Pieces continue each other, all around the circle
    const auto &next = store.level1_segments()[(i + 1) % count];
    CHECK(distance(quad.mSegment.pn(), next.mSegment.p0()) < 1e-6);

    const auto *flattened =
        store.split_and_cache_quad_at(int(i), kFlattenTolerance);
    REQUIRE(flattened);
    const auto interval = flattened->mInterval;
    REQUIRE(!interval.is_empty());
    CHECK(interval.start() == count + lineCount);
    lineCount += interval.size();

    Point at = quad.mSegment.p0();
    for (size_t j = interval.start(); j < interval.end(); ++j) {
      const auto *line = store.get_split_segment_at(int(j));
      REQUIRE(line);
      CHECK(line->mSegment.is_line());
      CHECK(distance(line->mSegment.p0(), at) < 1e-6);
      checkCookie(store, *line);
      at = line->mSegment.pn();
    }
    CHECK(distance(at, quad.mSegment.pn()) < 1e-6);

    // Only once
    const auto *again =
        store.split_and_cache_quad_at(int(i), kFlattenTolerance);
    REQUIRE(again);
    CHECK(again->mInterval.start() == interval.start());
    CHECK(again->mInterval.end() == interval.end());
  }
  CHECK(!store.get_split_segment_at(int(count + lineCount)));
  CHECK(!store.get_split_segment_at(-1));
}
