// Copyright (C) 2026 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#include "fl_boolean_op_priv.h"
#include "fl_edge_store.h"
#include "fl_path_graph_storage.h"
#include "fl_vertex_index.h"
#include "test_path.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <vector>

using namespace flbool;
using namespace flbool::test;

namespace {

constexpr double kMaxDistance = 0.001;

/// Crosses itself at (50, 45), at two times that add up to 1
const Bezier3 kLoop{{0, 0}, {150, 80}, {-50, 80}, {100, 0}};

RawGraph graphWithVertices(const std::vector<Point> &points) {
  TestPath path;
  path.move_to(-500, -500);
  for (const auto &pt : points) {
    path.line_to(pt.x, pt.y);
  }
  path.close();
  return RawGraph::build_from_source(path);
}

std::vector<VertexIndex::Split> findOn(const Bezier3 &curve,
                                       const std::vector<Point> &points) {
  const auto graph = graphWithVertices(points);
  std::vector<VertexIndex::Split> splits;
  VertexIndex({&graph}).find_on(curve, kMaxDistance, kMaxDistance, splits);
  return splits;
}

}  // namespace

TEST_CASE("[vertex_index] finds vertices on a curve in the order of time") {
  const Bezier3 curve{{0, 0}, {20, 90}, {80, 90}, {100, 0}};
  const auto splits = findOn(curve, {curve.value_at(0.7), curve.value_at(0.01),
                                     curve.value_at(0.25), Point{50, 50}});
  REQUIRE(splits.size() == 3);
  CHECK(splits[0].mTime == doctest::Approx(0.01));
  CHECK(splits[1].mTime == doctest::Approx(0.25));
  CHECK(splits[2].mTime == doctest::Approx(0.7));
}

TEST_CASE("[vertex_index] only finds vertices that are close enough") {
  const Bezier3 curve{{0, 0}, {20, 90}, {80, 90}, {100, 0}};
  const auto top = curve.value_at(0.5);
  const Point near{top.x, top.y + 0.9 * kMaxDistance};
  const Point far{top.x, top.y + 1.1 * kMaxDistance};
  CHECK(findOn(curve, {far}).empty());

  const auto splits = findOn(curve, {near});
  REQUIRE(splits.size() == 1);
  CHECK(splits[0].mVertex.y == near.y);  // Not moved to the curve
}

TEST_CASE("[vertex_index] finds the same vertices along both axes") {
  const Bezier3 curve{{0, 0}, {20, 90}, {80, 90}, {100, 0}};
  const auto onCurve = curve.value_at(0.3);
  // Many others in the same column or row make it search along the other axis
  for (const Point step : {Point{0, 200}, Point{200, 0}}) {
    CAPTURE(step.x);
    std::vector<Point> points{onCurve};
    for (int i = 1; i <= 50; ++i) {
      points.push_back(onCurve + double(i) * step);
      points.push_back(onCurve - double(i) * step);
    }
    const auto graph = graphWithVertices(points);
    VertexIndex vertices({&graph});
    std::vector<VertexIndex::Split> splits;
    // It only sorts by y after enough searches
    for (int i = 0; i < 1200; ++i) {
      vertices.find_on(curve, kMaxDistance, kMaxDistance, splits);
      REQUIRE(splits.size() == 1);
      REQUIRE(splits[0].mTime == doctest::Approx(0.3));
      REQUIRE(splits[0].mVertex.x == onCurve.x);
      REQUIRE(splits[0].mVertex.y == onCurve.y);
    }
  }
}

TEST_CASE("[vertex_index] ignores the ends of a curve, and equal vertices") {
  const Bezier3 curve{{0, 0}, {20, 90}, {80, 90}, {100, 0}};
  const auto middle = curve.value_at(0.4);
  CHECK(findOn(curve, {curve.p0(), curve.pn()}).empty());
  CHECK(findOn(curve, {middle, middle}).size() == 1);
}

TEST_CASE("[vertex_index] finds both times where a curve crosses itself") {
  // x(t) = 50 for t = 0.5, and for two more times
  double t0 = 0.0;
  double t1 = 0.45;
  for (int i = 0; i < 100; ++i) {
    const double t = (t0 + t1) / 2;
    (kLoop.value_at(t).x < 50 ? t0 : t1) = t;
  }
  const auto splits = findOn(kLoop, {kLoop.value_at(t0)});
  // They have the same vertex, but are not next to each other on the curve
  REQUIRE(splits.size() == 2);
  CHECK(splits[0].mTime == doctest::Approx(t0));
  CHECK(splits[1].mTime == doctest::Approx(1 - t0));
}

TEST_CASE("[vertex_index] curves are split exactly at the vertices") {
  const auto source = circle(0, 0, 80);
  const auto graph = RawGraph::build_from_source(source);
  const auto onCurve = curve_of(graph, 0).to_cubic().value_at(0.3);
  const Point vertex{onCurve.x + 0.0005, onCurve.y};
  const auto other = graphWithVertices({vertex});

  for (const bool isSplit : {true, false}) {
    CAPTURE(isSplit);
    PathStoreContainer container;
    std::vector<SubSegRef> segments;
    constexpr double kPrecision = 100;
    const auto splits =
        isSplit ? CurveSplits(graph, other, 1 / kPrecision) : CurveSplits();
    Level1StoreBuilder(kPrecision, container, segments)
        .simplify_graph_to_store(0, graph, 0.005, 100, splits);
    const auto count =
        std::ranges::count_if(segments, [&](const SubSegRef &segment) {
          return segment.mSegment.p0().x == vertex.x * kPrecision &&
                 segment.mSegment.p0().y == vertex.y * kPrecision;
        });
    CHECK(count == (isSplit ? 1 : 0));

    // Still pieces of the same curves, and without gaps
    CHECK(container.m_curves[0].size() == graph.mEdges.size());
    for (size_t i = 0; i < segments.size(); ++i) {
      const auto &next = segments[(i + 1) % segments.size()];
      CHECK(length_squared_between_points(segments[i].mSegment.pn(),
                                          next.mSegment.p0()) < 1e-12);
    }
  }
}
