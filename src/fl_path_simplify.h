// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#pragma once

#include "fl_bezier.h"
#include "fl_curve_base_types.h"
#include "fl_geometry.h"

#include <cmath>
#include <vector>

namespace flbool {

namespace priv {

/// Splits quad into monotonic segments. It doesn't generate the one
/// right at startT
inline void simplify_quad_to_monotonic(Bezier2 c,
                                       std::vector<CoordsWithT> &output,
                                       double startT = 0.0, double endT = 1.0) {
  // split into monotonic curves (1, 2, or 3)
  //< -1 is considered invalid

  std::vector<double> splits{0.0, 1.0};

  // Denominator for the extremum formula: p0 - 2*p1 + p2
  auto den = c.m_p0 - 2.0 * c.m_p1 + c.m_p2;

  // Avoid division by zero if the curve is already linear in an axis
  if (std::abs(den.x) > FL_EPSILON_FLATNESS) {
    double tx = (c.m_p0.x - c.m_p1.x) / den.x;
    // A split is only necessary if the extremum is within the curve segment
    if (tx > FL_MIN_TIME_STEP && tx < 1.0 - FL_MIN_TIME_STEP) {
      splits.push_back(tx);
    }
  }

  if (std::abs(den.y) > FL_EPSILON_FLATNESS) {
    double ty = (c.m_p0.y - c.m_p1.y) / den.y;
    if (ty > FL_MIN_TIME_STEP && ty < 1.0 - FL_MIN_TIME_STEP) {
      splits.push_back(ty);
    }
  }

  if (splits.size() > 2) {
    std::sort(splits.begin(), splits.end());
    splits.erase(std::unique(splits.begin(), splits.end(),
                             [](double a, double b) {
                               return std::abs(a - b) < FL_MIN_TIME_STEP;
                             }),
                 splits.end());
  }

  if (splits.size() == 2) {
    output.push_back(CoordsWithT::quad_to(c.m_p1, c.m_p2, endT));
    return;
  }

  for (auto i = 0; i < splits.size() - 1; ++i) {
    double t0 = splits[i];
    double t1 = splits[i + 1];

    auto seg = c.split_between(t0, t1);

    double globalT = std::lerp(startT, endT, t1);
    output.push_back(CoordsWithT::quad_to(seg.m_p1, seg.m_p2, globalT));
  }
}

inline Point step_vector(const Bezier3 &c) {
  const auto v1 = c.m_p1 - c.m_p0;
  const auto v2 = c.m_p2 - c.m_p1;
  const auto v3 = c.m_p3 - c.m_p2;

  return v3 - v2 - v2 - v1;
}

/// Reasonable limit. I think a recursive approach is better for our purposes
/// than an incremental approach. Could easily be swapped in the future.
///
/// Downside of recursive is uneven segment sizes.
static constexpr int kMaxDepth = FL_REASONABLE_RECURSION_MAX;

/// Improved Cubic Approximation with Error Check via recursive algorithm
inline void approximate_cubic_to_quads(const Bezier3 &c, double tolerance,
                                       std::vector<CoordsWithT> &output,
                                       double t0, double t1, int depth = 0) {
  Point pc1 = lerp(c.m_p0, c.m_p1, 0.75);
  Point pc2 = lerp(c.m_p3, c.m_p2, 0.75);
  Point quadMid = lerp(pc1, pc2, 0.5);

  // Note: quadMid is always exactly the midpoint of the cubic, so the error has
  // to be measured inside of each half.
  const Bezier2 quad0{c.m_p0, pc1, quadMid};
  const Bezier2 quad1{quadMid, pc2, c.m_p3};
  const double errorSq = std::max(
      length_squared_between_points(c.value_at(0.25), quad0.value_at(0.5)),
      length_squared_between_points(c.value_at(0.75), quad1.value_at(0.5)));

  if (errorSq > tolerance * tolerance && depth < kMaxDepth) {
    auto [cLeft, cRight] = c.split_at_half();
    double midT = (t0 + t1) * 0.5;
    approximate_cubic_to_quads(cLeft, tolerance, output, t0, midT, depth + 1);
    approximate_cubic_to_quads(cRight, tolerance, output, midT, t1, depth + 1);
  } else {
    simplify_quad_to_monotonic(quad0, output, t0, (t0 + t1) * 0.5);
    simplify_quad_to_monotonic(quad1, output, (t0 + t1) * 0.5, t1);
  }
}

} // namespace priv

std::vector<CoordsWithT> simplify_to_monotonic(const Bezier2 &input) {
  std::vector<CoordsWithT> out;
  out.reserve(4);
  out.push_back(CoordsWithT::move_to(input.p0(), 0.0));
  priv::simplify_quad_to_monotonic(input, out);
  return out;
}

/// @param[in] tolerance - max distance between cubic and quad approximation,
///                        measured at the middle of each quad. This tolerance
///                        is a heuristic.
std::vector<CoordsWithT> simplify_to_monotonic(const Bezier3 &input,
                                               double tolerance) {
  std::vector<CoordsWithT> out;
  out.push_back(CoordsWithT::move_to(input.p0(), 0.0));
  priv::approximate_cubic_to_quads(input, tolerance, out, 0.0, 1.0);
  return out;
}

} // namespace flbool
