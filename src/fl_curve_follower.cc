// Copyright (C) 2026 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#include "fl_curve_follower.h"

#include <algorithm>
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

/// Whether a part of a curve is close to a piece of another one, given that
/// both go in the same direction
bool isPartClose(const Bezier3 &curve,
                 double t0,
                 double t1,
                 const Bezier3 &piece,
                 double toleranceSq) {
  // Two cubics are never further apart than their control points
  const auto a = curve.split_between(t0, t1).points();
  const auto b = piece.points();
  return std::ranges::equal(a, b, [&](const Point &p, const Point &q) {
    return length_squared_between_points(p, q) <= toleranceSq;
  });
}

/// The same if at least one of them is a conic. There is no such simple limit
/// then, as equal shapes can have different times, so this compares points.
template <typename CurveA, typename CurveB>
bool isPartClose(const CurveA &curve,
                 double t0,
                 double t1,
                 const CurveB &piece,
                 double toleranceSq) {
  // Neither can turn often enough to get away and back between two of them
  constexpr int kSteps = 8;
  for (int i = 0; i <= kSteps; ++i) {
    const double part = double(i) / kSteps;
    const auto pt = piece.value_at(part);
    const double t =
        std::clamp(closest_time(curve, pt, std::lerp(t0, t1, part)), t0, t1);
    if (length_squared_between_points(pt, curve.value_at(t)) > toleranceSq) {
      return false;
    }
  }
  return true;
}

/// Whether a piece goes in about the same direction as a curve at time `t`
template <typename CurveA, typename CurveB>
bool isSameDirection(const CurveA &curve, double t, const CurveB &piece) {
  // A piece without length has no direction, and is fine
  const auto chord = piece.pn() - piece.p0();
  const auto derivative = curve.derivative_at(t);
  const double cosine = dot_product(chord, derivative);
  return cosine >= 0 && cosine * cosine >= kMinCosineSq *
                                               length_squared(chord) *
                                               length_squared(derivative);
}

}  // namespace

template <typename CurveT>
double closest_time(const CurveT &curve, const Point &pt, double guess) {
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

template double closest_time(const Bezier3 &, const Point &, double);
template double closest_time(const Conic &, const Point &, double);

CurveFollower::CurveFollower(const Curve &curve, double tolerance)
    : m_curve(curve.to_cubic_or_conic()) {
  auto maxTolerance = [](const Rect &box) {
    return kMaxRelativeTolerance * std::max(box.width(), box.height());
  };
  // The bounds are slow to compute, and only matter if the ends are close
  const auto ends = std::visit(
      [](const auto &c) { return Rect::make_from_corners(c.p0(), c.pn()); },
      m_curve);
  if (maxTolerance(ends) < tolerance) {
    tolerance = std::min(tolerance, maxTolerance(curve.bounds()));
  }
  m_tolerance_sq = tolerance * tolerance;
}

std::optional<double> CurveFollower::follow(const Curve &piece,
                                            double t,
                                            bool isForward) const {
  return std::visit(
      [&](const auto &curve, const auto &other) -> std::optional<double> {
        // Never move the other way, the piece may be shorter than the tolerance
        const double end =
            isForward ? std::max(closest_time(curve, other.pn(), t), t)
                      : std::min(closest_time(curve, other.p0(), t), t);
        const auto [t0, t1] = std::minmax(t, end);
        // Without the direction, the two sides of a thin shape are close too
        if (isPartClose(curve, t0, t1, other, m_tolerance_sq) &&
            isSameDirection(curve, (t0 + t1) / 2, other)) {
          return end;
        }
        return {};
      },
      m_curve, piece.to_cubic_or_conic());
}

bool CurveFollower::is_same_place(double t0, double t1) const {
  return std::visit(
      [&](const auto &curve) {
        const auto part = curve.split_between(t0, t1);
        return std::ranges::all_of(part.points(), [&](const Point &pt) {
          return length_squared_between_points(part.p0(), pt) <= m_tolerance_sq;
        });
      },
      m_curve);
}

}  // namespace flbool
