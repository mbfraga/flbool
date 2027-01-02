// Copyright (C) 2026 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#pragma once

#include <optional>
#include <variant>

#include "fl_bezier.h"
#include "fl_curve.h"

namespace flbool {

/// Closest time to `pt` in the same stretch of the curve as `guess`. Only for
/// `Bezier3` and `Conic`.
template <typename CurveT>
[[nodiscard]] double closest_time(const CurveT &curve,
                                  const Point &pt,
                                  double guess);

/// Follows a curve along the pieces of other curves, for as long as they stay
/// close to each other.
///
/// Every piece is compared with the curve itself, so errors do not add up.
class CurveFollower {
 public:
  /// @param[in] tolerance - how far a piece may be from the curve, in units.
  /// Lowered for small curves, or everything would be close to them.
  CurveFollower(const Curve &curve, double tolerance);

  /// Time where `piece` ends, given the time `t` where it starts. The opposite
  /// if going back. Null if the piece does not stay close to the curve, or has
  /// another direction.
  [[nodiscard]] std::optional<double> follow(const Curve &piece,
                                             double t,
                                             bool isForward) const;

  /// Whether the curve stays within the tolerance between two times
  [[nodiscard]] bool is_same_place(double t0, double t1) const;

 private:
  std::variant<Bezier3, Conic> m_curve;
  double m_tolerance_sq;
};

}  // namespace flbool
