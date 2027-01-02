// Copyright (C) 2026 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#include "../include/flbool/fl_queries.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <optional>
#include <variant>
#include <vector>

#include "fl_boolean_op_priv.h"
#include "fl_curve.h"
#include "fl_geometry.h"
#include "fl_math.h"
#include "fl_path_graph_storage.h"

namespace flbool {

namespace {

/// How often a curve crosses the ray from `pt` along the x axis upwards
/// (towards larger y), minus how often it does so downwards
///
/// Only for `Bezier3` and `Conic`
template <typename CurveT>
int crossingsOf(const CurveT &curve, const Point &pt) {
  // Split where it turns around in y. Between these times, it crosses the
  // height of the point at most once. Only heights at the splits decide if it
  // does, so curves that share a point never both count it, or both miss it.
  std::array<double, 4> times{0.0, 1.0, 1.0, 1.0};
  const auto [a, b, c] = curve.derivative_coefficients();
  if (const auto turns = solve_quadratic(a.y, 0.5 * b.y, c.y)) {
    times[1] = std::clamp(turns->m_x0, 0.0, 1.0);
    times[2] = std::clamp(turns->m_x1, 0.0, 1.0);
  }

  int result = 0;
  auto from = curve.p0();
  for (size_t i = 1; i < times.size(); ++i) {
    const auto to = curve.value_at(times[i]);
    const bool isUp = from.y <= pt.y;
    if (isUp != (to.y <= pt.y)) {
      // Halve it until nothing is left, which is as precise as doubles are
      constexpr int kSteps = 53;
      double t0 = times[i - 1];
      double t1 = times[i];
      for (int step = 0; step < kSteps; ++step) {
        const double mid = (t0 + t1) / 2;
        if ((curve.value_at(mid).y <= pt.y) == isUp) {
          t0 = mid;
        } else {
          t1 = mid;
        }
      }
      if (curve.value_at(t0).x > pt.x) {
        result += isUp ? 1 : -1;
      }
    }
    from = to;
  }
  return result;
}

/// Twice the area between a curve and the lines from its ends to `origin`
double doubleAreaOf(const Bezier3 &c, Point origin) {
  const auto p0 = c.p0() - origin;
  const auto p1 = c.p1() - origin;
  const auto p2 = c.p2() - origin;
  const auto pn = c.pn() - origin;
  return 0.6 * (cross_product(p0, p1) + cross_product(p2, pn)) +
         0.3 * (cross_product(p0, p2) + cross_product(p1, p2) +
                cross_product(p1, pn)) +
         0.1 * cross_product(p0, pn);
}

/// Which part of the triangle of its control points is between a conic and the
/// line from its start to its end. 2/3 for a quad, which has a weight of 1.
double filledPartOf(double weight) {
  // The formulas below divide two tiny numbers here, so use the Taylor series
  const double x = weight - 1.0;
  if (std::abs(x) < 1e-4) {
    return 2.0 / 3.0 + x * (4.0 / 15.0 - x * (6.0 / 35.0));
  }
  // It is an affine map of a circle, or of a hyperbola if the weight is over 1
  const double root = std::sqrt(std::abs(x * (weight + 1.0)));
  const double segment = weight < 1.0 ? std::acos(weight) - weight * root
                                      : weight * root - std::acosh(weight);
  return weight * segment / (root * root * root);
}

/// The same for a conic
double doubleAreaOf(const Conic &c, Point origin) {
  const double triangle = cross_product(c.p1() - c.p0(), c.pn() - c.p0());
  return cross_product(c.p0() - origin, c.pn() - origin) +
         triangle * filledPartOf(c.shape_weight());
}

}  // namespace

BooleanStatus has_area(const std::vector<const IPathSource *> &paths,
                       BooleanOptions opts,
                       bool *result) {
  if (!result) {
    return BooleanStatus::NoResult;
  }
  RawGraph a, b;
  const auto status = prepare_last_step(paths, opts, a, b);
  if (status != BooleanStatus::Ok) {
    return status;
  }

  if (is_trivially_empty(a, b, opts)) {
    *result = false;
    return status;
  }
  auto edgeStore = create_edge_store(a, b, opts);
  *result =
      !create_result_graph(edgeStore, a, b, opts).rawGraph().mEdges.empty();
  return status;
}

double signed_area(const IPathSource &path) {
  const auto graph = RawGraph::build_from_source(path);
  if (graph.mEdges.empty()) {
    return 0;
  }

  // Twice the area between each curve and a point of the path. That is closer
  // than (0, 0), for precision. All figures are closed, so any point will do.
  const auto origin = graph.mNodes.front().pt();
  double sum = 0;
  for (EdgeId id = 0; graph.mayHaveEdge(id); ++id) {
    sum += std::visit(
        [&](const auto &curve) { return doubleAreaOf(curve, origin); },
        curve_of(graph, id).to_cubic_or_conic());
  }
  return sum / 2;
}

std::optional<PathBounds> bounds(const IPathSource &path) {
  const auto box = bounds_of(RawGraph::build_from_source(path));
  if (!box) {
    return {};
  }
  return PathBounds{box->left(), box->top(), box->right(), box->bottom()};
}

int winding_at(const IPathSource &path, double x, double y) {
  const auto graph = RawGraph::build_from_source(path);
  int result = 0;
  for (EdgeId id = 0; graph.mayHaveEdge(id); ++id) {
    result += std::visit(
        [&](const auto &curve) { return crossingsOf(curve, {x, y}); },
        curve_of(graph, id).to_cubic_or_conic());
  }
  return result;
}

bool contains(const IPathSource &path,
              double x,
              double y,
              WindingOperator winding) {
  return is_inside(winding_at(path, x, y), winding);
}

}  // namespace flbool
