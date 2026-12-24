// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga
//
// copied/adapted from redgeometry https://github.com/redplant3d/redgeometry
// Credit to yzrmn and MIT license may apply partially or entirely
// See THIRD_PARTY_LICENSES

#include "fl_bezier.h"

#include <algorithm>
#include <cmath>

namespace flbool {

namespace {

/// Largest rounding error to expect in a control point, relative to its
/// coordinates. A few operations on doubles are off by about 1e-15.
constexpr double kTangentEpsilon = 1e-14;

/// Whether two control points only differ by rounding, so that the direction
/// between them is random.
///
/// Relative to the coordinates as rounding errors are. An absolute epsilon also
/// skips control points that matter if the curve is tiny.
bool is_same_control(const Point &a, const Point &b) {
  const double size =
      std::max({std::abs(a.x), std::abs(a.y), std::abs(b.x), std::abs(b.y)});
  return epsilon_equals(a, b, kTangentEpsilon * size);
}

}  // namespace

Point Bezier2::tangent_start() const {
  if (!is_same_control(m_p1, m_p0)) {
    return m_p1 - m_p0;
  }
  return m_p2 - m_p1;
}

Point Bezier2::tangent_end() const {
  if (!is_same_control(m_p2, m_p1)) {
    return m_p2 - m_p1;
  }
  return m_p1 - m_p0;
}

Point Bezier2::derivative_at(double t) const {
  if constexpr (kEvalWithDecasteljau) {
    const auto p01 = lerp(m_p0, m_p1, t);
    const auto p12 = lerp(m_p1, m_p2, t);
    return (p12 - p01) * 2.0;
  } else {
    // It's just a lerp between the vector differences, scaled by 2
    auto d0 = m_p1 - m_p0;
    auto d1 = m_p2 - m_p1;
    return (d0 * (1.0 - t) + d1 * t) * 2.0;
  }
}

Point Bezier3::tangent_start() const {
  if (!is_same_control(m_p1, m_p0)) {
    return m_p1 - m_p0;
  } else if (!is_same_control(m_p2, m_p1)) {
    return m_p2 - m_p1;
  }
  return m_p3 - m_p2;
}

Point Bezier3::tangent_end() const {
  if (!is_same_control(m_p3, m_p2)) {
    return m_p3 - m_p2;
  } else if (!is_same_control(m_p2, m_p1)) {
    return m_p2 - m_p1;
  }
  return m_p1 - m_p0;
}

Point Bezier3::derivative_at(double t) const {
  const auto v1 = (m_p1 - m_p0);
  const auto v2 = (m_p2 - m_p1);
  const auto v3 = (m_p3 - m_p2);
  if constexpr (kEvalWithDecasteljau) {
    const auto a = lerp(v1, v2, t);
    const auto b = lerp(v2, v3, t);
    return lerp(a, b, t) * 3.0;
  } else {
    const double mt = 1.0 - t;
    return (v1 * (mt * mt) + v2 * (2.0 * mt * t) + v3 * (t * t)) * 3.0;
  }
}

}  // namespace flbool
