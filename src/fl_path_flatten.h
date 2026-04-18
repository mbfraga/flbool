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

/// Fixes step with minimum value if necessary. This is to avoid infinite
/// or as-bad-as-infinite iterations
inline double fix_step(double step) {
  return step >= FL_MIN_TIME_STEP ? step : FL_MIN_TIME_STEP;
}

void flatten_quad_incremental(const Bezier2 &c, double ftol,
                              std::vector<CoordWithT> &output, double t0 = 0.0,
                              double t1 = 1.0, bool openEnd = false) {
  const auto [qa, qb, qc] = c.coefficients();

  // Smallest parameter step to satisfy tolerance condition
  const auto step = std::sqrt((4.0 * ftol) / std::sqrt(length_squared(qa)));

  const int numSteps = static_cast<int>(std::round(1.0 / fix_step(step)));

  double lastGlobalT = t1;
  for (int i = 0; i < numSteps; ++i) {
    double t = double(i) * step;
    // Evaluate points (Horner's method)
    const auto p = (((qa * t) + qb) * t) + qc;

    lastGlobalT = rescaled_t(t, t0, t1);
    output.push_back({p, lastGlobalT});
  }

  if (!openEnd) {
    output.push_back({c.m_p2, t1});
  }
}

inline double fix_tolerance(double tolerance) {
  FL_ASSERT(tolerance > 0);
  return std::max(0.0, tolerance);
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
