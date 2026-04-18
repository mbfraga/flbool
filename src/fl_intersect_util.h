// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#pragma once

#include "fl_bezier.h"
#include "fl_geometry.h"

#include <vector>

namespace flbool {

namespace IntersectUtils {

inline std::optional<Point> intersection_between_segments(const Segment &a,
                                                          const Segment &b) {
  if (equals(a.p0(), b.p0()) || equals(a.p0(), b.pn()) ||
      equals(a.pn(), b.p0()) || equals(a.pn(), b.pn())) {
    // No intersection because segments are adjacent
    return std::nullopt;
  }

  const auto a10 = signed_area(b.p0(), b.pn(), a.p0());
  const auto a11 = signed_area(b.p0(), b.pn(), a.pn());
  const auto t = solve_linear(a11 - a10, a10);

  if (t < 0 || t > 1 || std::isnan(t)) {
    return std::nullopt;
  }

  const auto a20 = signed_area(a.p0(), a.pn(), b.p0());
  const auto a21 = signed_area(a.p0(), a.pn(), b.pn());
  const auto u = solve_linear(a21 - a20, a20);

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

  // Use a small epsilon for robust floating-point comparison
  const double epsilon = FL_EPSILON;
  return p.x >= minX - epsilon && p.x <= maxX + epsilon &&
         p.y >= minY - epsilon && p.y <= maxY + epsilon;
}

// don't really know if this is efficient
std::vector<Point> intersectQuadWithSegment(const Bezier2 &quad,
                                            const Bezier1 &segment) {
  std::vector<Point> intersections;

  const auto a0 = signed_area(segment.m_p0, segment.m_p1, quad.m_p0);
  const auto a1 = signed_area(segment.m_p0, segment.m_p1, quad.m_p1);
  const auto a2 = signed_area(segment.m_p0, segment.m_p1, quad.m_p2);

  const auto v1 = a1 - a0;
  const auto v2 = a2 - a1;

  const auto r = solve_quadratic(v2 - v1, v1, a0);
  if (!r) {
    return intersections;
  }

  if (r->mX0 >= 0 && r->mX0 <= 1) {
    if (auto p = quad.value_at(r->mX0); is_point_on_segment(p, segment)) {
      intersections.push_back(p);
    }
  }

  if (!epsilon_equals(r->mX0, r->mX1) && r->mX1 >= 0 && r->mX1 <= 1) {
    if (auto p = quad.value_at(r->mX1); is_point_on_segment(p, segment)) {
      intersections.push_back(p);
    }
  }
  return intersections;
}

} // namespace IntersectUtils

} // namespace flbool
