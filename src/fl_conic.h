// Copyright (C) 2026 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <utility>

#include "fl_bezier.h"
#include "fl_geometry.h"
#include "fl_math.h"

namespace flbool {

/// Quad where every point has a weight, such as an arc of a circle or ellipse.
///
/// Paths only have a weight for the control point. But parts of such a curve
/// need all of them to keep its times: like for other curves, time `t` of the
/// part between `t0` and `t1` is time `lerp(t0, t1, t)` of the whole curve.
///
/// Weights have to be positive. Only their ratios matter, so the one of the
/// start is always 1.
struct Conic {
  struct Cmds {
    Point m_p1;
    double m_w1;
    double m_w2;

    /// Weight of the control point if both ends had a weight of 1. That is the
    /// same shape, but with other times.
    [[nodiscard]] double shape_weight() const { return m_w1 / std::sqrt(m_w2); }
  };

  [[nodiscard]] Point p0() const { return m_p0; }
  [[nodiscard]] Point p1() const { return m_p1; }
  [[nodiscard]] Point pn() const { return m_p2; }

  [[nodiscard]] double shape_weight() const {
    return Cmds{m_p1, m_w1, m_w2}.shape_weight();
  }

  /// The curve never leaves the hull of these
  [[nodiscard]] std::array<Point, 3> points() const {
    return {m_p0, m_p1, m_p2};
  }

  /// The same as for a cubic, but only up to a positive factor that depends on
  /// the time. So these have the same zeros and signs as the derivative.
  [[nodiscard]] std::array<Point, 3> derivative_coefficients() const {
    const auto v1 = m_w1 * (m_p1 - m_p0);
    const auto v = m_w2 * (m_p2 - m_p0);
    const auto v2 = m_w1 * m_w2 * (m_p2 - m_p1);
    return {v1 - v + v2, v - 2.0 * v1, v1};
  }

  [[nodiscard]] Rect bounds() const {
    auto r = Rect::make_from_corners(m_p0, m_p2);
    BezierUtil::enclose_extrema(*this, r);
    return r;
  }

  /// Exactly `p0` and `pn` at the ends
  [[nodiscard]] Point value_at(double t) const { return blossom(t, t).first; }

  [[nodiscard]] Point derivative_at(double t) const {
    const double s = 1.0 - t;
    const double weight = s * s + 2.0 * s * t * m_w1 + t * t * m_w2;
    return ((m_p1 - m_p0) * (s * s * m_w1) + (m_p2 - m_p0) * (s * t * m_w2) +
            (m_p2 - m_p1) * (t * t * m_w1 * m_w2)) *
           (2.0 / (weight * weight));
  }

  [[nodiscard]] Conic split_between(double t0, double t1) const {
    const auto [p0, w0] = blossom(t0, t0);
    const auto [p1, w1] = blossom(t0, t1);
    const auto [p2, w2] = blossom(t1, t1);
    return {p0, p1, p2, w1 / w0, w2 / w0};
  }

  [[nodiscard]] std::pair<Conic, Conic> split_at(double t) const {
    return {split_between(0.0, t), split_between(t, 1.0)};
  }

  /// Optimized scenario to split_at(0.5)
  [[nodiscard]] std::pair<Conic, Conic> split_at_half() const {
    // Twice the weights, and the points times those
    const double w01 = 1.0 + m_w1;
    const double w12 = m_w1 + m_w2;
    const double w012 = w01 + w12;
    const Point weighted1 = m_p1 * m_w1;
    const Point sum01 = m_p0 + weighted1;
    const Point sum12 = weighted1 + m_p2 * m_w2;
    const Point p01 = sum01 * (1.0 / w01);
    const Point p12 = sum12 * (1.0 / w12);
    const double inverse = 1.0 / w012;
    const Point p012 = (sum01 + sum12) * inverse;
    return {Conic{m_p0, p01, p012, 0.5 * w01, 0.25 * w012},
            Conic{p012, p12, m_p2, 2.0 * w12 * inverse, 4.0 * m_w2 * inverse}};
  }

  [[nodiscard]] Conic reversed() const {
    return {m_p2, m_p1, m_p0, m_w1 / m_w2, 1.0 / m_w2};
  }

  [[nodiscard]] Conic with_ends(Point p0, Point pn) const {
    return {p0, m_p1, pn, m_w1, m_w2};
  }

  // The direction at the ends does not depend on the weights

  [[nodiscard]] Point tangent_start() const {
    return Bezier2(m_p0, m_p1, m_p2).tangent_start();
  }

  [[nodiscard]] Point tangent_end() const {
    return Bezier2(m_p0, m_p1, m_p2).tangent_end();
  }

  Point m_p0;
  Point m_p1;
  Point m_p2;
  double m_w1;  ///< Of the control point
  double m_w2;  ///< Of the end

 private:
  /// Interpolates with `t0` first and then with `t1`. Returns the point and its
  /// weight. See `Bezier2::split_between`.
  [[nodiscard]] std::pair<Point, double> blossom(double t0, double t1) const {
    const double s0 = 1.0 - t0;
    const double s1 = 1.0 - t1;
    const double k0 = s0 * s1;
    const double k1 = (s0 * t1 + t0 * s1) * m_w1;
    const double k2 = t0 * t1 * m_w2;
    const double weight = k0 + k1 + k2;
    return {m_p0 * (k0 / weight) + m_p1 * (k1 / weight) + m_p2 * (k2 / weight),
            weight};
  }
};

/// Halving a conic divides the error of a cubic by about 16, so this is only
/// reached if the tolerance is too small for the precision of a double
inline constexpr int kMaxConicDepth = 10;

/// Cubic with the same ends and derivatives there as a conic, if that is about
/// `tolerance` away from it at the same times, or less. Only checks a few
/// times, in between it can be up to 1.2 times that.
///
/// `depth` is how often the conic can still be halved. If it can not, the cubic
/// is returned however far away it is.
[[nodiscard]] inline std::optional<Bezier3> approximate_with_cubic(
    const Conic &c,
    double tolerance,
    int depth = kMaxConicDepth) {
  const Bezier3 cubic{
      c.p0(), c.p0() + (c.p1() - c.p0()) * (2.0 / 3.0 * c.m_w1),
      c.pn() - (c.pn() - c.p1()) * (2.0 / 3.0 * c.m_w1 / c.m_w2), c.pn()};
  if (depth == 0) {
    return cubic;
  }
  for (const double t : {0.5, 0.25, 0.75}) {
    // Distance times the weight, to avoid a division
    const double s = 1.0 - t;
    const double k0 = s * s;
    const double k1 = 2.0 * s * t * c.m_w1;
    const double k2 = t * t * c.m_w2;
    const double limit = tolerance * (k0 + k1 + k2);
    const Point pt = cubic.value_at(t);
    if (length_squared((c.p0() - pt) * k0 + (c.p1() - pt) * k1 +
                       (c.pn() - pt) * k2) > limit * limit) {
      return {};
    }
  }
  return cubic;
}

/// Whether all parts of a conic that are found by halving it are monotonic in x
/// and y, and so are the control points of `approximate_with_cubic` for them.
[[nodiscard]] inline bool is_monotonic_when_halved(const Conic &c) {
  // The weights of both halves are between those of the whole. As long as none
  // is more than 1.5 times another one, the control points of the cubic are
  // between those of the conic: they are 2/3 times that ratio of the way from
  // an end to the control point.
  constexpr double kMaxRatio = 1.5;
  const auto [min, max] = std::minmax({1.0, c.m_w1, c.m_w2});
  auto isBetween = [](double a, double b, double c) {
    return (a <= b && b <= c) || (a >= b && b >= c);
  };
  return max <= kMaxRatio * min && isBetween(c.m_p0.x, c.m_p1.x, c.m_p2.x) &&
         isBetween(c.m_p0.y, c.m_p1.y, c.m_p2.y);
}

/// Conic for which `is_monotonic_when_halved` is true, and how often it can
/// still be halved
struct MonoConic {
  Conic m_curve;
  int m_depth;
};

/// Splits a conic into parts, in order: calls `addConic(MonoConic, t0, t1)` for
/// those that are known to be monotonic, and `addCubic(cubic, t0, t1)` for
/// others, once a cubic is at most `tolerance` away at the same time.
///
/// All parts are found by halving. So the cubics are the same, however much of
/// a conic is left to be split later.
///
/// `t0` and `t1` are the times of the conic in the curve it is a part of.
template <typename AddConic, typename AddCubic>
void split_to_monotonic(const Conic &c,
                        double tolerance,
                        double t0,
                        double t1,
                        AddConic &&addConic,
                        AddCubic &&addCubic,
                        int depth = kMaxConicDepth) {
  if (is_monotonic_when_halved(c)) {
    addConic(MonoConic{c, depth}, t0, t1);
    return;
  }
  if (const auto cubic = approximate_with_cubic(c, tolerance, depth)) {
    addCubic(*cubic, t0, t1);
    return;
  }
  const auto [first, second] = c.split_at_half();
  const double middle = (t0 + t1) * 0.5;
  split_to_monotonic(first, tolerance, t0, middle, addConic, addCubic,
                     depth - 1);
  split_to_monotonic(second, tolerance, middle, t1, addConic, addCubic,
                     depth - 1);
}

}  // namespace flbool
