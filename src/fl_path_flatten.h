// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#pragma once

#include "fl_assert.h"
#include "fl_bezier.h"
#include "fl_curve_base_types.h"

#include <vector>

namespace flbool {

namespace priv {

/// Prevents infinite loops or excessive memory allocation for degenerate
/// curves.
static constexpr int FL_MAX_FLATTEN_STEPS = 1024;

/// Fixes step with minimum value if necessary. This is to avoid infinite
/// or as-bad-as-infinite iterations
inline double fix_step(double step) {
  return step >= FL_MIN_TIME_STEP ? step : FL_MIN_TIME_STEP;
}

void flatten_quad_incremental(const Bezier2 &c, double ftol,
                              std::vector<CoordWithT> &output, double t0 = 0.0,
                              double t1 = 1.0, bool openEnd = false) {
  const auto [qa, qb, qc] = c.coefficients();
  const double accel_sq = length_squared(qa);

  int num_steps = 0;
  double step;

  if (accel_sq < FL_EPSILON) {
    // Linear case
    num_steps = 1;
    step = 1.0;
  } else {
    // Step size calculation: dt = sqrt(4 * tolerance / |acceleration|)
    // Note: |acceleration| for Bezier2 is |P0 - 2P1 + P2|
    step = std::sqrt((4.0 * ftol) / std::sqrt(accel_sq));

    step = fix_step(step);

    num_steps = static_cast<int>(std::ceil(1.0 / step));
    num_steps = std::clamp(num_steps, 1, FL_MAX_FLATTEN_STEPS);

    step = 1.0 / static_cast<double>(num_steps);
  }

  output.reserve(output.size() + static_cast<size_t>(num_steps) + 1);

  for (int i = 0; i < num_steps; ++i) {
    double t = double(i) * step;
    // Evaluate points (Horner's method)
    const auto p = (((qa * t) + qb) * t) + qc;

    double globalT = rescaled_t(t, t0, t1);
    output.push_back({p, globalT});
  }

  if (!openEnd) {
    output.push_back({c.m_p2, t1});
  }
}

inline double fix_tolerance(double tolerance) {
  FL_ASSERT(tolerance > 0);
  return std::max(FL_EPSILON_FLATNESS, tolerance);
}

} // namespace priv

std::vector<CoordWithT> flatten_curve_incremental(const Bezier2 &input,
                                                  double flattenTolerance) {
  std::vector<CoordWithT> result;
  priv::flatten_quad_incremental(input, priv::fix_tolerance(flattenTolerance),
                                 result);
  return result;
}

} // namespace flbool
