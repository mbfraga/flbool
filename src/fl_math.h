// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga
//
// This code is copied/adapted from Blend2D <https://blend2d.com> and therefore
// it is partly or wholly licensed under Zlib
// See THIRD_PARTY_LICENSES

#pragma once

#include <cmath>
#include <numbers>
#include <optional>
#include <utility>

namespace flbool {

static constexpr double FL_EPSILON = 1e-10;
static constexpr double FL_EPSILON_FLATNESS = 1e-6;

// Curve operations may use this as a minimum step value.
static constexpr double FL_MIN_TIME_STEP = 1e-5;

/// Whether a curve can be split at this time: not at, or almost at, its ends
inline constexpr bool is_inner_time(double t) {
  return t > FL_MIN_TIME_STEP && t < 1.0 - FL_MIN_TIME_STEP;
}

static constexpr int FL_REASONABLE_RECURSION_MAX = 64;

static constexpr double FL_PI = std::numbers::pi;
static constexpr double FL_PI2 = 2 * FL_PI;

/// Naive epsilon equals. The epsilon is absolute, it does not scale with the
/// values.
inline constexpr bool epsilon_equals(double v1,
                                     double v2,
                                     double epsilon = FL_EPSILON) {
  return std::abs(v1 - v2) <= epsilon;
}

/// Solves `a * x + b = 0` for `x`.
///
/// Does not check for zero a.
inline double solve_linear(double a, double b) {
  return -b / a;
}

struct QuadraticSolution {
  double m_x0 = 0.0;
  double m_x1 = 0.0;
};

/// Solves `a*x^2 + 2*b*x + c = 0` for real `x`.
///
/// @param a quadratic coefficient
/// @param half_b HALF the linear coefficient
/// @param c
///
/// @return Results are sorted such that m_x0 <= m_x1. std::nullopt if roots are
/// complex, or if both `a` and `half_b` are zero.
///
/// If only `a` is zero, one result is infinite and the other is the root of the
/// linear equation.
///
/// References:
/// - James F. Blinn.
///   *How to Solve a Quadratic Equation (Part 1-2)*.
///   IEEE Computer Graphics and Applications.
inline std::optional<QuadraticSolution> solve_quadratic(double a,
                                                        double half_b,
                                                        double c) {
  if (a == 0 && half_b == 0) {
    return std::nullopt;
  }

  auto d = (half_b * half_b) - (a * c);
  if (d < 0) {
    return std::nullopt;
  }

  // Two roots
  d = std::sqrt(d);

  double x0;
  double x1;

  // Use Blinn's method for stability.
  if (half_b > 0) {
    double q = -half_b - d;
    x0 = q / a;
    x1 = c / q;
  } else if (half_b < 0) {
    double q = -half_b + d;
    x0 = q / a;
    x1 = c / q;
  } else {
    // Case b == 0: ax^2 + c = 0 => x = +/- sqrt(-c/a)
    x0 = d / a;
    x1 = -d / a;
  }

  // Explicitly enforce the sorted invariant.
  if (x0 > x1) {
    std::swap(x0, x1);
  }
  return QuadraticSolution{x0, x1};
}

}  // namespace flbool
