// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#pragma once

#include "fl_assert.h"
#include "fl_bezier.h"
#include "fl_curve_base_types.h"
#include "fl_geometry.h"
#include "fl_math.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace flbool {

namespace priv {

/// Prevents excessive memory allocation for huge curves.
static constexpr int FL_MAX_FLATTEN_STEPS = 1024;

}  // namespace priv

/// Approximates a quad with lines, at uniform time steps. Replaces the contents
/// of `result`, which then includes both endpoints.
///
/// @param[in] tolerance - max distance between the quad and the lines. This is
///                        guaranteed, unless it takes more than
///                        `FL_MAX_FLATTEN_STEPS` lines. Has to be positive, and
///                        is at least `FL_EPSILON_FLATNESS`.
inline void flatten_curve_incremental(const Bezier2 &c,
                                      double tolerance,
                                      std::vector<CoordWithT> &result) {
  FL_ASSERT(tolerance > 0);
  tolerance = std::max(FL_EPSILON_FLATNESS, tolerance);

  const auto accel = c.m_p0 - 2.0 * c.m_p1 + c.m_p2;
  const double accel_sq = length_squared(accel);

  int num_steps = 1;

  if (accel_sq > FL_EPSILON_FLATNESS * FL_EPSILON_FLATNESS) {
    // A line over a time step dt is off by |acceleration| * dt^2 / 4
    const double step = std::sqrt((4.0 * tolerance) / std::sqrt(accel_sq));

    // Clamp before the cast, huge curves do not fit in an int
    num_steps = static_cast<int>(std::clamp(
        std::ceil(1.0 / step), 1.0, double(priv::FL_MAX_FLATTEN_STEPS)));
  }

  const double step = 1.0 / static_cast<double>(num_steps);

  result.clear();
  result.reserve(static_cast<size_t>(num_steps) + 1);
  result.push_back({c.m_p0, 0.0});

  for (int i = 1; i < num_steps; ++i) {
    // Could theoretically use Horner's Method...but this should be more stable
    const double t = static_cast<double>(i) * step;
    result.push_back({c.value_at(t), t});
  }

  result.push_back({c.m_p2, 1.0});
}

}  // namespace flbool
