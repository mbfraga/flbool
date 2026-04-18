// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga
//
// This code is copied/adapted from Blend2D <https://blend2d.com> and therefore
// it is partly or wholely lincensed under Zlib

#pragma once

#include <cmath>
#include <numbers>
#include <optional>

namespace flbool {

static constexpr double FL_EPSILON = 1e-10;
static constexpr double FL_EPSILON_FLATNESS = 1e-6;
static constexpr double FL_EPSILON_OFFSET_QUAD = 1e-5;

// Curve operations may use this as a minimum step value.
static constexpr double FL_MIN_TIME_STEP = 1e-5;

static constexpr double FL_PI = std::numbers::pi;
static constexpr double FL_PI2 = 2 * FL_PI;

/// Naive epsilon equals. In theory this is sufficient for fireloom
inline constexpr bool epsilon_equals(double v1, double v2,
                                     double epsilon = FL_EPSILON) {
  return std::abs(v1 - v2) <= epsilon;
}

/// Make sure min and max are min and max
inline void rectify_min_max(double &min, double &max) {
    if (max < min) {
        double t = min;
        min = max;
        max = t;
    }
}

inline double rescaled_t(double localT, double t0, double t1) {
  // return t at some time localT between t0 and t1
  return std::lerp(t0, t1, localT);
}

/// Solves `a * x + b = 0` for `x`.
///
/// Does not check for zero a.
inline double solve_linear(double a, double b) { return -b / a; }

struct QuadraticSolution {
  double mX0 = 0.0;
  double mX1 = 0.0;
};

/// Solves `a * x^2 + 2 * b * x + c = 0` for real `x`.
/// Results are sorted
///
/// Precondition: a != 0.0
///
/// References:
/// - James F. Blinn.
///   *How to Solve a Quadratic Equation (Part 1-2)*.
///   IEEE Computer Graphics and Applications.
inline std::optional<QuadraticSolution> solve_quadratic(double a, double b,
                                                        double c) {
  auto d = (b * b) - (a * c);
  if (d < 0) {
    return std::nullopt; // Complex roots
  }

  // Two roots
  d = std::sqrt(d);

  if (b > 0) {
    d = -b - d;
    return QuadraticSolution{c / d, d / a};
  } else if (b < 0) {
    d = -b + d;
    return QuadraticSolution{d / a, c / d};
  } else if (a * a >= c * c) {
    return QuadraticSolution{d / a, -d / a};
  }

  return QuadraticSolution{c / -d, c / d};
}

} // namespace flbool
