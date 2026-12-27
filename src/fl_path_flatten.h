// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#pragma once

#include "fl_assert.h"
#include "fl_bezier.h"
#include "fl_geometry.h"
#include "fl_math.h"

#include <algorithm>
#include <cmath>

namespace flbool {

namespace priv {

/// Prevents excessive memory allocation for huge curves.
static constexpr int FL_MAX_FLATTEN_STEPS = 1024;

}  // namespace priv

/// Number of lines, at uniform time steps, that approximate a quad.
///
/// @param[in] tolerance - max distance between the quad and the lines. This is
///                        guaranteed, unless it takes more than
///                        `FL_MAX_FLATTEN_STEPS` lines. Has to be positive, and
///                        is at least `FL_EPSILON_FLATNESS`.
[[nodiscard]] inline int flatten_step_count(const Bezier2 &c,
                                            double tolerance) {
  FL_ASSERT(tolerance > 0);
  tolerance = std::max(FL_EPSILON_FLATNESS, tolerance);

  const auto accel = c.m_p0 - 2.0 * c.m_p1 + c.m_p2;
  const double accel_sq = length_squared(accel);
  if (accel_sq <= FL_EPSILON_FLATNESS * FL_EPSILON_FLATNESS) {
    return 1;
  }

  // A line over a time step dt is off by |acceleration| * dt^2 / 4
  const double step = std::sqrt((4.0 * tolerance) / std::sqrt(accel_sq));

  // Clamp before the cast, huge curves do not fit in an int
  return static_cast<int>(std::clamp(std::ceil(1.0 / step), 1.0,
                                     double(priv::FL_MAX_FLATTEN_STEPS)));
}

}  // namespace flbool
