// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga
//
// copied/adapted from redgeometry https://github.com/redplant3d/redgeometry
// Credit to yzrmn and MIT license may apply partially or entirely

#pragma once

#include <algorithm>
#include <array>

#include "fl_assert.h"
#include "fl_geometry.h"

namespace flbool {

/// Use De Casteljau (true) or Berenstein (false)
/// De Casteljau should have better numerical stability
static constexpr bool kEvalWithDecasteljau = true;

namespace BezierUtil {

/// Return true if parameter is within 0 and 1
inline constexpr bool in_parameter_range(double t,
                                         double tolerance = FL_EPSILON) {
  return t >= -tolerance && t <= 1.0 + tolerance;
}

/// Modifies box to enclose point at time t in curve c
///
/// t must be in parameter range 0.0 - 1.0
template <typename BezierT>
inline void enclose_curve_at(const BezierT &c, double t, Rect &box) {
  if (t >= FL_EPSILON && t <= 1 + FL_EPSILON) {
    box.enclose(c.value_at(std::clamp(t, 0.0, 1.0)));
  }
}

} // namespace BezierUtil

struct Segment {

  inline Segment() = default;
  inline Segment(const Point &p0, const Point &p1) noexcept
      : m_p0(p0), m_p1(p1) {}

  [[nodiscard]] inline bool is_point() const {
    return epsilon_equals(m_p0, m_p1);
  }

  [[nodiscard]] inline Point p0() const { return m_p0; }
  [[nodiscard]] inline Point pn() const { return m_p1; }

  [[nodiscard]] inline Rect bounds() const {
    return Rect::make_from_corners(m_p0, m_p1);
  }

  [[nodiscard]] inline Point valueAt(double t) const {
    return lerp(m_p0, m_p1, t);
  }

  [[nodiscard]] inline double y_at_x(double x) const {
    double dx = m_p1.x - m_p0.x;
    if (std::abs(dx) < 1e-12) {
      return m_p0.y;
    }
    double t = (x - m_p0.x) / dx;
    return std::lerp(m_p0.y, m_p1.y, std::clamp(t, 0.0, 1.0));
  }

  [[nodiscard]] inline std::pair<Segment, Segment> split_at(double t) const {
    auto midPt = valueAt(t);
    return {Segment{m_p0, midPt}, Segment{midPt, m_p1}};
  }

  [[nodiscard]] inline Segment split_between(double t0, double t1) const {
    auto mid0 = valueAt(t0);
    auto mid1 = valueAt(t1);
    return {mid0, mid1};
  }

  [[nodiscard]] inline Segment reversed() const { return {m_p1, m_p0}; };

  Point m_p0;
  Point m_p1;
};

using Bezier1 = Segment;

struct Bezier2 {
  using Cmds = Point;

  inline Bezier2(const Point &p0, const Point &p1, const Point &p2) noexcept
      : m_p0(p0), m_p1(p1), m_p2(p2) {}

  [[nodiscard]] inline Point p0() const { return m_p0; }
  [[nodiscard]] inline Point p1() const { return m_p1; }
  [[nodiscard]] inline Point pn() const { return m_p2; }

  [[nodiscard]] std::array<Point, 3> coefficients() const;

  [[nodiscard]] std::pair<Point, Point> derivative_coefficients() const {
    const auto v1 = m_p1 - m_p0;
    const auto v2 = m_p2 - m_p1;

    // qqa = 2 * (v2 - v1)
    // qqb = v1 + v1
    const auto qqa = 2.0 * (v2 - v1);
    const auto qqb = v1 + v1;

    return {qqa, qqb};
  }

  [[nodiscard]] inline Rect bounds() const {
    auto r = Rect::make_from_corners(m_p0, m_p2);
    auto [qqa, qqb] = derivative_coefficients();

    // An axis that changes linearly has no extremum, but the other one may
    if (qqa.x != 0) {
      BezierUtil::enclose_curve_at(*this, solve_linear(qqa.x, qqb.x), r);
    }
    if (qqa.y != 0) {
      BezierUtil::enclose_curve_at(*this, solve_linear(qqa.y, qqb.y), r);
    }
    return r;
  }

  [[nodiscard]] Point value_at(double t) const {
    if constexpr (kEvalWithDecasteljau) {
      auto p01 = lerp(m_p0, m_p1, t);
      auto p12 = lerp(m_p1, m_p2, t);
      return lerp(p01, p12, t);
    } else {
      double mt = 1.0 - t;
      return m_p0 * (mt * mt) + m_p1 * (2.0 * mt * t) + m_p2 * (t * t);
    }
  }

  [[nodiscard]] inline std::pair<Bezier2, Bezier2> split_at(double t) const {
    const auto p01 = lerp(m_p0, m_p1, t);
    const auto p12 = lerp(m_p1, m_p2, t);

    const auto p012 = lerp(p01, p12, t);

    return {Bezier2{m_p0, p01, p012}, Bezier2{p012, p12, m_p2}};
  }

  /// Optimized scenario to split_at(0.5)
  [[nodiscard]] inline std::pair<Bezier2, Bezier2> split_at_half() const {
    const auto p01 = (m_p0 + m_p1) * 0.5;
    const auto p12 = (m_p1 + m_p2) * 0.5;
    const auto p012 = (p01 + p12) * 0.5;

    return {Bezier2{m_p0, p01, p012}, Bezier2{p012, p12, m_p2}};
  }

  [[nodiscard]] inline Bezier2 split_between(double t0, double t1) const {
    // Blossoming (Curves and Surfaces for CAGD by Gerald Farin)
    const auto t0p0 = lerp(m_p0, m_p1, t0);
    const auto t1p1 = lerp(m_p0, m_p1, t1);
    const auto t0p1 = lerp(m_p1, m_p2, t0);
    const auto t1p2 = lerp(m_p1, m_p2, t1);

    const auto tp0 = lerp(t0p0, t0p1, t0);
    const auto tp1 = lerp(t1p1, t1p2, t0);
    const auto tp2 = lerp(t1p1, t1p2, t1);

    return {tp0, tp1, tp2};
  }

  [[nodiscard]] inline Bezier2 reversed() const { return {m_p2, m_p1, m_p0}; };

  [[nodiscard]] Point tangent_start() const;

  [[nodiscard]] Point tangent_end() const;

  [[nodiscard]] Point derivative_at(double t) const;

  Point m_p0;
  Point m_p1;
  Point m_p2;
};

struct Bezier3 {
  struct Cmds {
    Point m_p0;
    Point m_p1;
  };

  [[nodiscard]] inline Point p0() const { return m_p0; }
  [[nodiscard]] inline Point p1() const { return m_p1; }
  [[nodiscard]] inline Point p2() const { return m_p2; }
  [[nodiscard]] inline Point pn() const { return m_p3; }

  [[nodiscard]] inline std::array<Point, 3> derivative_coefficients() const {
    const auto v1 = m_p1 - m_p0;
    const auto v2 = m_p2 - m_p1;
    const auto v3 = m_p3 - m_p2;

    // qqa = 3 * (v3 - v2 - v2 + v1);
    // qqb = 6 * (v2 - v1);
    // qqc = 3 * v1;
    const auto qqa = 3 * (v3 - v2 - v2 + v1);
    const auto qqb = 6.0 * (v2 - v1);
    const auto qqc = 3.0 * v1;

    return {qqa, qqb, qqc};
  }

  [[nodiscard]] inline Rect bounds() const {
    auto r = Rect::make_from_corners(m_p0, m_p3);
    auto [qqa, qqb, qqc] = derivative_coefficients();

    auto r1 = solve_quadratic(qqa.x, 0.5 * qqb.x, qqc.x);
    auto r2 = solve_quadratic(qqa.y, 0.5 * qqb.y, qqc.y);

    if (r1) {
      BezierUtil::enclose_curve_at(*this, r1->m_x0, r);
      BezierUtil::enclose_curve_at(*this, r1->m_x1, r);
    }

    if (r2) {
      BezierUtil::enclose_curve_at(*this, r2->m_x0, r);
      BezierUtil::enclose_curve_at(*this, r2->m_x1, r);
    }

    return r;
  }

  [[nodiscard]] inline Point value_at(double t) const {
    if constexpr (kEvalWithDecasteljau) {
      const auto p01 = lerp(m_p0, m_p1, t);
      const auto p12 = lerp(m_p1, m_p2, t);
      const auto p23 = lerp(m_p2, m_p3, t);

      const auto p012 = lerp(p01, p12, t);
      const auto p123 = lerp(p12, p23, t);

      return lerp(p012, p123, t);
    } else {
      double mt = 1.0 - t;
      double mt2 = mt * mt;
      double t2 = t * t;
      return m_p0 * (mt2 * mt) + m_p1 * (3.0 * mt2 * t) +
             m_p2 * (3.0 * mt * t2) + m_p3 * (t2 * t);
    }
  }

  [[nodiscard]] inline std::pair<Bezier3, Bezier3> split_at(double t) const {
    const auto p01 = lerp(m_p0, m_p1, t);
    const auto p12 = lerp(m_p1, m_p2, t);
    const auto p23 = lerp(m_p2, m_p3, t);

    const auto p012 = lerp(p01, p12, t);
    const auto p123 = lerp(p12, p23, t);

    const auto p0123 = lerp(p012, p123, t);

    return {Bezier3{m_p0, p01, p012, p0123}, Bezier3{p0123, p123, p23, m_p3}};
  }

  /// Optimized scenario to split_at(0.5)
  std::pair<Bezier3, Bezier3> split_at_half() const {
    const Point p01 = (m_p0 + m_p1) * 0.5;
    const Point p12 = (m_p1 + m_p2) * 0.5;
    const Point p23 = (m_p2 + m_p3) * 0.5;

    const Point p012 = (p01 + p12) * 0.5;
    const Point p123 = (p12 + p23) * 0.5;

    const Point p0123 = (p012 + p123) * 0.5;

    return {Bezier3{m_p0, p01, p012, p0123}, Bezier3{p0123, p123, p23, m_p3}};
  }

  [[nodiscard]] inline Bezier3 split_between(double t0, double t1) const {
    // Blossoming (Curves and Surfaces for CAGD by Gerald Farin)

    // --- First level of interpolations ---
    // These are the b(u, 0, 0), b(u, 0, 1), and b(u, 1, 1) blossom values.
    auto p01_t0 = lerp(m_p0, m_p1, t0);
    auto p12_t0 = lerp(m_p1, m_p2, t0);
    auto p23_t0 = lerp(m_p2, m_p3, t0);

    auto p01_t1 = lerp(m_p0, m_p1, t1);
    auto p12_t1 = lerp(m_p1, m_p2, t1);
    auto p23_t1 = lerp(m_p2, m_p3, t1);

    // --- Second level of interpolations ---
    // These are the b(t0, t0, 0), b(t0, t0, 1) and b(t1, t1, 0), b(t1, t1, 1)
    // values.
    auto p012_t0t0 = lerp(p01_t0, p12_t0, t0);
    auto p123_t0t0 = lerp(p12_t0, p23_t0, t0);

    auto p012_t1t1 = lerp(p01_t1, p12_t1, t1);
    auto p123_t1t1 = lerp(p12_t1, p23_t1, t1);

    // --- Final level control points ---
    // Q0 = b(t0, t0, t0)
    auto q0 = lerp(p012_t0t0, p123_t0t0, t0);
    // Q1 = b(t0, t0, t1)
    auto q1 = lerp(p012_t0t0, p123_t0t0, t1);
    // Q2 = b(t0, t1, t1) --- note that b(t0, t1, t1) is the same as b(t1, t1,
    // t0)
    auto q2 = lerp(p012_t1t1, p123_t1t1, t0);
    // Q3 = b(t1, t1, t1)
    auto q3 = lerp(p012_t1t1, p123_t1t1, t1);

    return {q0, q1, q2, q3};
  }

  [[nodiscard]] inline Bezier3 reversed() const {
    return {m_p3, m_p2, m_p1, m_p0};
  };

  [[nodiscard]] Point tangent_start() const;

  [[nodiscard]] Point tangent_end() const;

  [[nodiscard]] Point derivative_at(double t) const;

  /// Get closest time to `pt` starting from `startT` and moving forward
  ///
  /// Effectively finds points on line close to pt within threshold, and
  /// if returns the closest one to startT, that is between startT and 1.0
  [[nodiscard]] double closestForwardT(Point pt, double startT) const;

  Point m_p0;
  Point m_p1;
  Point m_p2;
  Point m_p3;
};

} // namespace flbool
