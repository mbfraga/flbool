// Copyright (C) 2026 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#include "fl_bezier.h"
#include "fl_path_graph.h"

#include <doctest/doctest.h>

#include <string>

using namespace flbool;

namespace {

/// Records the type of each command
struct CommandSink : IPathSink {
  void move_to(double, double) override { commands += 'M'; }
  void line_to(double, double) override { commands += 'L'; }
  void quad_to(double, double, double, double) override { commands += 'Q'; }
  void cubic_to(double, double, double, double, double, double) override {
    commands += 'C';
  }
  void close() override { commands += 'Z'; }

  std::string commands;
};

} // namespace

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

TEST_CASE("[path_graph] edgesBetweenNodes finds both directions") {
  PathGraph graph;
  const auto a = graph.addNode({0, 0});
  const auto b = graph.addNode({10, 0});
  const auto c = graph.addNode({10, 10});
  const auto edge = graph.connectNodes(a, b, CurveCtrl::make_line(), false);
  graph.connectNodes(b, c, CurveCtrl::make_line(), false);

  CHECK(graph.edgesBetweenNodes(a, b) == std::vector<EdgeId>{edge});
  CHECK(graph.edgesBetweenNodes(b, a) == std::vector<EdgeId>{edge});
  CHECK(graph.edgesBetweenNodes(a, c).empty());

  // Duplicate lines are rejected
  CHECK(graph.connectNodes(a, b, CurveCtrl::make_line(), false) == -1);
  CHECK(graph.numberOfEdges() == 2);
}

TEST_CASE("[path_graph] connecting a missing node fails") {
  PathGraph graph;
  const auto a = graph.addNode({0, 0});
  CHECK(graph.connectNodes(a, 7, CurveCtrl::make_line(), false) == -1);
}

TEST_CASE("[path_graph] removing an edge removes orphan nodes") {
  PathGraph graph;
  const auto a = graph.addNode({0, 0});
  const auto b = graph.addNode({10, 0});
  const auto c = graph.addNode({10, 10});
  const auto edge = graph.connectNodes(a, b, CurveCtrl::make_line(), false);
  graph.connectNodes(b, c, CurveCtrl::make_line(), false);

  CHECK(graph.removeEdge(edge) == FL_SUCCESS);
  CHECK_FALSE(graph.nodeById(a).active());
  CHECK(graph.nodeById(b).active());
  CHECK(graph.nodeById(c).active());
}

TEST_CASE("[path_graph] visit can be stopped") {
  PathGraph graph;
  graph.addNode({0, 0});
  graph.addNode({10, 0});
  int visited = 0;
  graph.forEachNode([&](NodeId, const Node &) {
    ++visited;
    return e_FL_KILL_VISIT;
  });
  CHECK(visited == 1);
}

TEST_CASE("[path_graph] quads are written once") {
  PathGraph graph;
  const auto a = graph.addNode({0, 0});
  const auto b = graph.addNode({10, 0});
  const auto c = graph.addNode({5, 10});
  graph.connectNodes(a, b, CurveCtrl::make_quad({5, -5}), false);
  graph.connectNodes(b, c, CurveCtrl::make_line(), false);
  graph.connectNodes(c, a, CurveCtrl::make_line(), false);

  CommandSink sink;
  graph.write_to_sink(sink);
  CHECK(sink.commands == "MQLLZ");
}
