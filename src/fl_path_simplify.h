// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#pragma once

#include "fl_bezier.h"
#include "fl_curve_base_types.h"
#include "fl_geometry.h"
#include "fl_math.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <utility>
#include <vector>

namespace flbool {

namespace priv {

/// Splits a quad into 1 to 3 quads that are monotonic in x and y, and appends
/// them to `output`. That has to end at the start of the quad already.
///
/// `startT` and `endT` are the times of the quad in the curve it is a part of.
inline void simplify_quad_to_monotonic(const Bezier2 &c,
                                       std::vector<CoordsWithT> &output,
                                       double startT,
                                       double endT) {
  // Start, up to one extremum per axis, and end
  std::array<double, 4> splits{0.0};
  size_t count = 1;

  auto add_extremum = [&](double p0, double p1, double den) {
    // An axis that changes linearly has no extremum. Do not use an epsilon, it
    // would be too large for small curves.
    if (den == 0.0) {
      return;
    }
    const double t = (p0 - p1) / den;
    // A split is only necessary if the extremum is within the curve segment
    if (is_inner_time(t)) {
      splits[count++] = t;
    }
  };

  const auto den = c.m_p0 - 2.0 * c.m_p1 + c.m_p2;
  add_extremum(c.m_p0.x, c.m_p1.x, den.x);
  add_extremum(c.m_p0.y, c.m_p1.y, den.y);

  if (count == 1) {
    output.push_back(CoordsWithT::quad_to(c.m_p1, c.m_p2, endT));
    return;
  }

  if (count == 3) {
    if (splits[1] > splits[2]) {
      std::swap(splits[1], splits[2]);
    }
    if (splits[2] - splits[1] < FL_MIN_TIME_STEP) {
      --count;
    }
  }
  splits[count++] = 1.0;

  for (size_t i = 0; i + 1 < count; ++i) {
    const double t0 = splits[i];
    const double t1 = splits[i + 1];

    const auto seg = c.split_between(t0, t1);

    const double globalT = std::lerp(startT, endT, t1);
    output.push_back(CoordsWithT::quad_to(seg.m_p1, seg.m_p2, globalT));
  }
}

/// Halving a cubic this many times is enough for errors of 1e10 times the
/// tolerance. Prevents running out of memory for more than that.
static constexpr int kMaxCubicDepth = 12;

/// Approximates a cubic by two quads. They meet at the middle of the cubic.
inline std::pair<Bezier2, Bezier2> approximate_with_two_quads(
    const Bezier3 &c) {
  const Point pc1 = lerp(c.m_p0, c.m_p1, 0.75);
  const Point pc2 = lerp(c.m_p3, c.m_p2, 0.75);
  const Point middle = lerp(pc1, pc2, 0.5);
  return {{c.m_p0, pc1, middle}, {middle, pc2, c.m_p3}};
}

/// How often to halve a cubic, so that two quads are close enough to each part.
///
/// The error is proportional to the third difference of the control points,
/// which is the same all along the cubic. So it is as large in both halves, and
/// halving always divides it by 8.
inline int cubic_depth(const Bezier3 &c, double tolerance) {
  // The error has to be measured inside of the halves, as the middle is exact.
  // The largest one is at 2/3 of a half, and is 32/27 of the one measured here.
  const auto [quad0, quad1] = approximate_with_two_quads(c);
  const double errorSq = std::max(
      length_squared_between_points(c.value_at(0.25), quad0.value_at(0.5)),
      length_squared_between_points(c.value_at(0.75), quad1.value_at(0.5)));

  const double toleranceSq = tolerance * tolerance;
  int depth = 0;
  for (double e = errorSq; e > toleranceSq && depth < kMaxCubicDepth; ++depth) {
    e /= 64.0;
  }
  return depth;
}

/// I think a recursive approach is better for our purposes than an incremental
/// approach. Could easily be swapped in the future.
inline void approximate_cubic_to_quads(const Bezier3 &c,
                                       int depth,
                                       std::vector<CoordsWithT> &output,
                                       double t0,
                                       double t1) {
  const double midT = (t0 + t1) * 0.5;
  if (depth > 0) {
    const auto [left, right] = c.split_at_half();
    approximate_cubic_to_quads(left, depth - 1, output, t0, midT);
    approximate_cubic_to_quads(right, depth - 1, output, midT, t1);
    return;
  }
  const auto [quad0, quad1] = approximate_with_two_quads(c);
  simplify_quad_to_monotonic(quad0, output, t0, midT);
  simplify_quad_to_monotonic(quad1, output, midT, t1);
}

}  // namespace priv

/// Appends a MOVE_TO and quads that are monotonic in x and y to `output`.
///
/// `startT` and `endT` are the times of the quad in the curve it is a part of.
inline void simplify_to_monotonic(const Bezier2 &input,
                                  std::vector<CoordsWithT> &output,
                                  double startT,
                                  double endT) {
  output.push_back(CoordsWithT::move_to(input.p0(), startT));
  priv::simplify_quad_to_monotonic(input, output, startT, endT);
}

/// Appends a MOVE_TO and quads that are monotonic in x and y to `output`.
///
/// `startT` and `endT` are the times of the cubic in the curve it is a part of.
///
/// @param[in] tolerance - max distance between cubic and quad approximation,
///                        measured at the middle of each quad. The real
///                        distance can be up to 19% larger.
inline void simplify_to_monotonic(const Bezier3 &input,
                                  double tolerance,
                                  std::vector<CoordsWithT> &output,
                                  double startT,
                                  double endT) {
  output.push_back(CoordsWithT::move_to(input.p0(), startT));
  priv::approximate_cubic_to_quads(input, priv::cubic_depth(input, tolerance),
                                   output, startT, endT);
}

}  // namespace flbool
