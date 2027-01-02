// Copyright (C) 2026 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#include "fl_curve.h"
#include "fl_path_graph.h"
#include "test_path.h"
#include "testutil_path_graph_utils.h"

#include <doctest/doctest.h>

#include <string>
#include <utility>
#include <vector>

using namespace flbool;
using namespace flbool::test;

namespace {

/// Records the type of each command
struct CommandSink : IPathSink {
  void move_to(double, double) override { commands += 'M'; }
  void line_to(double, double) override { commands += 'L'; }
  void quad_to(double, double, double, double) override { commands += 'Q'; }
  void cubic_to(double, double, double, double, double, double) override {
    commands += 'C';
  }
  void conic_to(double, double, double, double, double) override {
    commands += 'W';
  }
  void close() override { commands += 'Z'; }

  std::string commands;
};

}  // namespace

TEST_CASE("[bezier] quad bounds with one linear axis") {
  const auto box = Bezier2({0, 0}, {5, 10}, {10, 0}).bounds();
  CHECK(box.left() == doctest::Approx(0));
  CHECK(box.right() == doctest::Approx(10));
  CHECK(box.top() == doctest::Approx(0));
  CHECK(box.bottom() == doctest::Approx(5));
}

TEST_CASE("[bezier] cubic bounds include the end point, not the control") {
  const auto box = Bezier3{{0, 0}, {0, 10}, {20, 10}, {20, 0}}.bounds();
  CHECK(box.left() == doctest::Approx(0));
  CHECK(box.right() == doctest::Approx(20));
  CHECK(box.top() == doctest::Approx(0));
  CHECK(box.bottom() == doctest::Approx(7.5));
}

TEST_CASE("[bezier] quad split_at_half matches split_at") {
  const Bezier2 quad({1, 2}, {5, 10}, {9, 3});
  const auto [half0, half1] = quad.split_at_half();
  const auto [ref0, ref1] = quad.split_at(0.5);
  CHECK(epsilon_equals(half0.pn(), ref0.pn()));
  CHECK(epsilon_equals(half1.p0(), ref1.p0()));
}

TEST_CASE("[curve] compare finds reversed curves") {
  const auto line = Curve::make_line({0, 0}, {10, 5});
  const auto quad = Curve::make_quad({0, 0}, {5, 10}, {10, 0});
  const auto cubic = Curve::make_cubic({0, 0}, {10, 20}, {30, 25}, {40, 0});
  const auto loop = Curve::make_cubic({0, 0}, {50, 40}, {-30, 60}, {0, 0});

  for (const auto &curve : {line, quad, cubic, loop}) {
    CHECK(curve.compare(curve) == CurveComp::e_SAME);
    CHECK(curve.compare(curve.reversed()) == CurveComp::e_REVERSED);
  }

  const auto otherLoop = Curve::make_cubic({0, 0}, {50, 40}, {-30, 70}, {0, 0});
  CHECK(loop.compare(otherLoop) == CurveComp::e_DIFFERENT);
  CHECK(line.compare(quad) == CurveComp::e_DIFFERENT);
}

TEST_CASE("[path_graph] quads are written once") {
  RawGraph raw;
  const auto a = raw.add_node({0, 0});
  const auto b = raw.add_node({10, 0});
  const auto c = raw.add_node({5, 10});
  raw.add_edge(a, b, {CurveCtrl::make_quad({5, -5}), {}});
  raw.add_edge(b, c, {CurveCtrl::make_line(), {}});
  raw.add_edge(c, a, {CurveCtrl::make_line(), {}});
  const PathGraph graph(std::move(raw));

  CommandSink sink;
  graph.write_to_sink(sink);
  CHECK(sink.commands == "MQLLZ");

  // M, Q (2 points), L, L and Z
  CHECK(testutil::PathGraphUtils::graph_to_path(graph).size() == 6);
}

TEST_CASE("[path_graph] paths do not change on the way through a graph") {
  auto twoCircles = circle(50, 50, 30);
  for (const auto &cmd : circle(60, 60, 30).cmds) {
    twoCircles.cmds.push_back(cmd);
  }

  // With the closing line, as results always have it
  const auto box = polygon({{30, 30}, {90, 30}, {90, 60}, {30, 60}, {30, 30}});
  for (const auto &path : {box, circle(50, 50, 30), twoCircles}) {
    TestPath result;
    PathGraph(RawGraph::build_from_source(path)).write_to_sink(result);
    REQUIRE(result.cmds.size() == path.cmds.size());
    for (size_t i = 0; i < path.cmds.size(); ++i) {
      CAPTURE(i);
      const auto &from = path.cmds[i];
      const auto &to = result.cmds[i];
      CHECK(from.type == to.type);
      for (const auto &[p, q] :
           {std::pair{from.c0, to.c0}, std::pair{from.c1, to.c1},
            std::pair{from.p, to.p}}) {
        CHECK(p.x == q.x);
        CHECK(p.y == q.y);
      }
    }
  }
}

TEST_CASE("[path_graph] adjacency lists keep the order of the edges") {
  RawGraph graph;
  for (int i = 0; i < 4; ++i) {
    graph.add_node({double(i), 0});
  }
  for (const auto &[from, to] :
       {std::pair{2, 0}, {0, 2}, {2, 0}, {0, 3}, {2, 2}}) {
    graph.add_edge(from, to, {CurveCtrl::make_line(), {}});
  }

  using Ids = std::vector<EdgeId>;
  const AdjacencyLists lists(graph);
  auto incoming = [&](NodeId id) {
    const auto edges = lists.incomingEdges(id);
    return Ids(edges.begin(), edges.end());
  };
  auto outgoing = [&](NodeId id) {
    const auto edges = lists.outgoingEdges(id);
    return Ids(edges.begin(), edges.end());
  };
  CHECK(incoming(0) == Ids{0, 2});
  CHECK(outgoing(0) == Ids{1, 3});
  CHECK(incoming(1).empty());
  CHECK(outgoing(1).empty());
  CHECK(incoming(2) == Ids{1, 4});
  CHECK(outgoing(2) == Ids{0, 2, 4});
  CHECK(incoming(3) == Ids{3});
  CHECK(outgoing(3).empty());
  CHECK(incoming(-1).empty());
  CHECK(outgoing(4).empty());
}
