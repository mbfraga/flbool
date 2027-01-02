// Copyright (C) 2026 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#include "fl_curve_follower.h"

#include <algorithm>
#include <array>
#include <cmath>

#include "fl_geometry.h"
#include "fl_math.h"

namespace flbool {

namespace {

/// Largest tolerance, relative to the size of the curve
constexpr double kMaxRelativeTolerance = 1.0 / 16.0;

/// Pieces are short, so this converges in 2 or 3 steps
constexpr int kMaxNewtonSteps = 8;

/// Square of the cosine of the largest angle between a piece and the curve, 45
/// degrees
constexpr double kMinCosineSq = 0.5;

}  // namespace

double closest_time(const Bezier3 &curve, const Point &pt, double guess) {
  double t = guess;
  for (int i = 0; i < kMaxNewtonSteps; ++i) {
    const auto derivative = curve.derivative_at(t);
    const double speedSq = length_squared(derivative);
    if (speedSq == 0.0) {
      break;
    }
    const double next = std::clamp(
        t + dot_product(pt - curve.value_at(t), derivative) / speedSq, 0.0,
        1.0);
    const bool isDone = epsilon_equals(next, t, FL_MIN_TIME_STEP);
    t = next;
    if (isDone) {
      break;
    }
  }
  return t;
}

CurveFollower::CurveFollower(const Curve &curve, double tolerance)
    : m_curve(curve.to_cubic()) {
  auto maxTolerance = [](const Rect &box) {
    return kMaxRelativeTolerance * std::max(box.width(), box.height());
  };
  // The bounds are slow to compute, and only matter if the ends are close
  const auto ends = Rect::make_from_corners(m_curve.p0(), m_curve.pn());
  if (maxTolerance(ends) < tolerance) {
    tolerance = std::min(tolerance, maxTolerance(curve.bounds()));
  }
  m_tolerance_sq = tolerance * tolerance;
}

std::optional<double> CurveFollower::follow(const Curve &piece,
                                            double t,
                                            bool isForward) const {
  const auto cubic = piece.to_cubic();
  // Never move the other way, the piece may be shorter than the tolerance
  const double end = isForward
                         ? std::max(closest_time(m_curve, cubic.pn(), t), t)
                         : std::min(closest_time(m_curve, cubic.p0(), t), t);
  const auto [t0, t1] = std::minmax(t, end);
  return is_close(cubic, t0, t1) ? std::optional(end) : std::nullopt;
}

bool CurveFollower::is_same_place(double t0, double t1) const {
  const auto part = m_curve.split_between(t0, t1);
  return std::ranges::all_of(
      std::array{part.p1(), part.p2(), part.pn()}, [&](const Point &pt) {
        return length_squared_between_points(part.p0(), pt) <= m_tolerance_sq;
      });
}

bool CurveFollower::is_close(const Bezier3 &piece, double t0, double t1) const {
  // Two cubics are never further apart than their control points
  const auto part = m_curve.split_between(t0, t1);
  for (const auto &distance :
       {part.p0() - piece.p0(), part.p1() - piece.p1(), part.p2() - piece.p2(),
        part.pn() - piece.pn()}) {
    if (length_squared(distance) > m_tolerance_sq) {
      return false;
    }
  }

  // Otherwise the two sides of a thin shape are close too. A piece without
  // length has no direction, and is fine.
  const auto chord = piece.pn() - piece.p0();
  const auto derivative = m_curve.derivative_at((t0 + t1) / 2);
  const double cosine = dot_product(chord, derivative);
  return cosine >= 0 && cosine * cosine >= kMinCosineSq *
                                               length_squared(chord) *
                                               length_squared(derivative);
}

}  // namespace flbool
