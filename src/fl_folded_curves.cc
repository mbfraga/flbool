// Copyright (C) 2026 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#include "fl_folded_curves.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <variant>

#include "fl_bezier.h"
#include "fl_boolean_op_priv.h"
#include "fl_curve.h"
#include "fl_geometry.h"
#include "fl_math.h"
#include "fl_path_graph_storage.h"

namespace flbool {

namespace {

/// Times where a curve turns back, in order
struct Turns {
  void add(double t) {
    if (is_inner_time(t)) {
      mTimes[mCount++] = t;
    }
  }

  std::array<double, 2> mTimes{};
  size_t mCount = 0;
};

/// Direction of the line through the start of a curve that all control points
/// are on. Zero if there is none.
template <size_t N>
Point findLine(const std::array<Point, N> &controls, double tolerance) {
  const auto line = *std::ranges::max_element(
      controls, {}, [](Point p) { return length_squared(p); });
  const double maxCross = tolerance * std::sqrt(length_squared(line));
  const bool isOnLine = std::ranges::all_of(controls, [&](Point p) {
    return std::abs(cross_product(line, p)) <= maxCross;
  });
  return isOnLine ? line : Point{0, 0};
}

Turns findTurns(const Bezier2 &c, double tolerance) {
  const auto line =
      findLine(std::array{c.p1() - c.p0(), c.pn() - c.p0()}, tolerance);
  const auto [a, b] = c.derivative_coefficients();
  Turns turns;
  if (const double slope = dot_product(a, line); slope != 0.0) {
    turns.add(solve_linear(slope, dot_product(b, line)));
  }
  return turns;
}

/// Turns of a curve with a quadratic derivative along a line, if there is one
template <typename CurveT>
Turns findTurnsAlong(Point line, const CurveT &c) {
  const auto [a, b, d] = c.derivative_coefficients();
  Turns turns;
  if (const auto roots =
          solve_quadratic(dot_product(a, line), 0.5 * dot_product(b, line),
                          dot_product(d, line))) {
    turns.add(roots->m_x0);
    turns.add(roots->m_x1);
  }
  return turns;
}

Turns findTurns(const Bezier3 &c, double tolerance) {
  return findTurnsAlong(
      findLine(std::array{c.p1() - c.p0(), c.p2() - c.p0(), c.pn() - c.p0()},
               tolerance),
      c);
}

Turns findTurns(const Conic &c, double tolerance) {
  return findTurnsAlong(
      findLine(std::array{c.p1() - c.p0(), c.pn() - c.p0()}, tolerance), c);
}

template <typename BezierT>
void replaceIfFolded(RawGraph &graph,
                     EdgeId id,
                     const BezierT &curve,
                     double tolerance) {
  const auto turns = findTurns(curve, tolerance);
  if (turns.mCount == 0) {
    return;
  }

  const auto [from, to] = graph.edgeById(id);
  const auto source = graph.edgeDataById(id).mSource;
  auto dataOf = [&source](double t0, double t1) {
    return EdgeData{CurveCtrl::make_line(),
                    {source.m_path, source.m_command,
                     std::lerp(source.m_t0, source.m_t1, t0),
                     std::lerp(source.m_t0, source.m_t1, t1)}};
  };

  double t0 = 0.0;
  NodeId last = from;
  for (size_t i = 0; i < turns.mCount; ++i) {
    const double t1 = turns.mTimes[i];
    const NodeId turn = graph.add_node(curve.value_at(t1));
    graph.add_edge(last, turn, dataOf(t0, t1));
    last = turn;
    t0 = t1;
  }
  // The last line takes the place of the curve
  graph.mEdges[size_t(id)] = Edge{last, to};
  graph.mEdgeData[size_t(id)] = dataOf(t0, 1.0);
}

}  // namespace

void replace_folded_curves(RawGraph &graph, double tolerance) {
  // Only the original edges, not the lines that are added
  const auto count = EdgeId(graph.mEdges.size());
  for (EdgeId id = 0; id < count; ++id) {
    const auto curve = curve_of(graph, id);
    if (const auto *quad = std::get_if<Bezier2>(&curve.data())) {
      replaceIfFolded(graph, id, *quad, tolerance);
    } else if (const auto *cubic = std::get_if<Bezier3>(&curve.data())) {
      replaceIfFolded(graph, id, *cubic, tolerance);
    } else if (const auto *conic = std::get_if<Conic>(&curve.data())) {
      replaceIfFolded(graph, id, *conic, tolerance);
    }
  }
}

}  // namespace flbool
