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
                              std::vector<CoordWithT> &output, double t0,
                              double t1) {

  const auto accel = c.m_p0 - 2.0 * c.m_p1 + c.m_p2;
  const double accel_sq = length_squared(accel);

  int num_steps = 1;
  double step = 1.0;

  if (accel_sq > FL_EPSILON_FLATNESS * FL_EPSILON_FLATNESS) {
    // Step size calculation: dt = sqrt(4 * tolerance / |acceleration|)
    step = std::sqrt((4.0 * ftol) / std::sqrt(accel_sq));

    num_steps = static_cast<int>(std::ceil(1.0 / step));
    num_steps = std::clamp(num_steps, 1, FL_MAX_FLATTEN_STEPS);

    step = 1.0 / static_cast<double>(num_steps);
  }

  const double global_step = step * (t1 - t0);

  output.reserve(output.size() + static_cast<size_t>(num_steps) + 1);

  // It is expected that t0 split is added by the caller, so skip step 0
  for (int i = 1; i < num_steps; ++i) {
    double local_t = static_cast<double>(i) * step;

    // Could theoretically use Horner's Method...but this should be more stable
    const Point p = c.value_at(local_t);

    double global_t = t0 + static_cast<double>(i) * global_step;
    output.push_back({p, global_t});
  }

  output.push_back({c.m_p2, t1});
}

inline double fix_tolerance(double tolerance) {
  FL_ASSERT(tolerance > 0);
  return std::max(FL_EPSILON_FLATNESS, tolerance);
}

} // namespace priv

/// @param[in] flattenTolerance - tolerance for flatten algorithm, it relates to
///                               the distance between a quad segment and it's
///                               approximation as a line. (perpendicular
///                               distance). This tolerance is guaranteed unless
///                               global maximum values are reached
std::vector<CoordWithT> flatten_curve_incremental(const Bezier2 &input,
                                                  double flattenTolerance) {
  std::vector<CoordWithT> result;
  result.push_back({input.m_p0, 0.0});
  priv::flatten_quad_incremental(input, priv::fix_tolerance(flattenTolerance),
                                 result, 0.0, 1.0);
  return result;
}

} // namespace flbool
