// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#pragma once

#include "fl_bezier.h"
#include "fl_geometry.h"

#include <span>
#include <vector>

namespace flbool {

namespace IntersectUtils {

inline std::optional<Point> intersection_between_segments(const Segment &a,
                                                          const Segment &b) {
  if (equals(a.p0(), b.p0()) || equals(a.p0(), b.pn()) ||
      equals(a.pn(), b.p0()) || equals(a.pn(), b.pn())) {
    // No intersection because segments are adjacent
    // Note: paths sharing vertices will not show an intersection here.
    // I think this is ok because all endpoints will be added.
    return std::nullopt;
  }

  const auto a10 = signed_area(b.p0(), b.pn(), a.p0());
  const auto a11 = signed_area(b.p0(), b.pn(), a.pn());

  const auto denom_t = a11 - a10;

  // Parallel check
  if (epsilon_equals(denom_t, 0.0)) {
    return std::nullopt;
  }

  const auto t = solve_linear(denom_t, a10);

  if (t < 0 || t > 1 || std::isnan(t)) {
    return std::nullopt;
  }

  const auto a20 = signed_area(a.p0(), a.pn(), b.p0());
  const auto a21 = signed_area(a.p0(), a.pn(), b.pn());

  const auto denom_u = a21 - a20;

  if (epsilon_equals(denom_u, 0.0)) {
    return std::nullopt;
  }

  const auto u = solve_linear(denom_u, a20);

  if (u < 0 || u > 1 || std::isnan(u)) {
    return std::nullopt;
  }

  const auto p0 = lerp(a.p0(), a.pn(), t);
  const auto p1 = lerp(b.p0(), b.pn(), u);

  return lerp(p0, p1, 0.5);
}

// Helper function to check if a point is on a line segment
// This assumes the point is already known to be collinear.
bool is_point_on_segment(const Point &p, const Bezier1 &segment) {
  // Check if the point's coordinates are between the segment's endpoint
  // coordinates
  double minX = segment.m_p0.x;
  double maxX = segment.m_p1.x;
  double minY = segment.m_p0.y;
  double maxY = segment.m_p1.y;

  rectify_min_max(minX, maxX);
  rectify_min_max(minY, maxY);

  return p.x >= minX - FL_EPSILON && p.x <= maxX + FL_EPSILON &&
         p.y >= minY - FL_EPSILON && p.y <= maxY + FL_EPSILON;
}

struct IntersectionResult {
  [[nodiscard]] inline bool empty() const { return m_count == 0; }
  [[nodiscard]] inline size_t size() const { return m_count; }

  [[nodiscard]] inline Point front() const { return m_points[0]; }

  [[nodiscard]] std::span<const Point> view() const {
    return {m_points.data(), static_cast<size_t>(m_count)};
  }

  void push(Point p) {
    FL_ASSERT(m_count < 2, "IntersectionResult overflow");
    if (m_count < 2) {
      m_points[m_count++] = p;
    }
  }

  std::array<Point, 2> m_points;
  size_t m_count = 0;
};

IntersectionResult intersectQuadWithSegment(const Bezier2 &quad,
                                            const Bezier1 &segment) {
  IntersectionResult results;

  const auto a0 = signed_area(segment.m_p0, segment.m_p1, quad.m_p0);
  const auto a1 = signed_area(segment.m_p0, segment.m_p1, quad.m_p1);
  const auto a2 = signed_area(segment.m_p0, segment.m_p1, quad.m_p2);

  const auto v1 = a1 - a0;
  const auto v2 = a2 - a1;

  // a = v2-v1, b = v1 (for 2b), c = a0
  const auto r = solve_quadratic(v2 - v1, v1, a0);
  if (!r) {
    return results;
  }

  auto check_and_add = [&](double t) {
    if (t >= 0.0 && t <= 1.0) {
      Point p = quad.value_at(t);
      if (is_point_on_segment(p, segment)) {
        results.push(p);
      }
    }
  };

  check_and_add(r->m_x0);
  if (!epsilon_equals(r->m_x0, r->m_x1)) {
    check_and_add(r->m_x1);
  }

  return results;
}

} // namespace IntersectUtils

} // namespace flbool
