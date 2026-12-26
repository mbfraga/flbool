// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#pragma once

#include "fl_bezier.h"
#include "fl_geometry.h"
#include "fl_math.h"

#include <cmath>
#include <optional>
#include <utility>

namespace flbool {

namespace IntersectUtils {

/// How far apart overlapping segments may be, in snap rounding pixels
inline constexpr double kMaxOverlapDistance = 0.1;

/// Where the shorter one of two segments from `start` ends, if that is on the
/// longer one.
///
/// Happens if a path turns back on itself. The longer one has to be split
/// there. Otherwise rounding moves it away from the shorter one, and leaves a
/// gap between them.
[[nodiscard]] inline std::optional<Point> end_of_overlap(Point start,
                                                         Point end0,
                                                         Point end1) {
  if (dot_product(end0 - start, end1 - start) <= 0) {
    return std::nullopt;
  }
  if (length_squared_between_points(start, end0) >
      length_squared_between_points(start, end1)) {
    std::swap(end0, end1);
  }
  if (equals(end0, end1) || distance_squared_to_segment(end0, start, end1) >
                                kMaxOverlapDistance * kMaxOverlapDistance) {
    return std::nullopt;
  }
  return end0;
}

/// Returns the point where two segments cross, in snap rounding pixels.
///
/// Only meant for finding pixels to split at. The endpoints of all segments are
/// pixels already, so crossings at or very near an endpoint may be missed. For
/// the same reason there is no result for parallel segments, even if they
/// overlap, unless they share an endpoint.
[[nodiscard]] inline std::optional<Point> intersection_between_segments(
    const Segment &a,
    const Segment &b) {
  // With a shared endpoint they can only meet there, or overlap
  if (equals(a.p0(), b.p0())) {
    return end_of_overlap(a.p0(), a.pn(), b.pn());
  }
  if (equals(a.p0(), b.pn())) {
    return end_of_overlap(a.p0(), a.pn(), b.p0());
  }
  if (equals(a.pn(), b.p0())) {
    return end_of_overlap(a.pn(), a.p0(), b.pn());
  }
  if (equals(a.pn(), b.pn())) {
    return end_of_overlap(a.pn(), a.p0(), b.p0());
  }

  const auto a10 = signed_area(b.p0(), b.pn(), a.p0());
  const auto a11 = signed_area(b.p0(), b.pn(), a.pn());

  const auto denom_t = a11 - a10;

  // Parallel check. This is an area, so it also skips segments that are nearly
  // parallel or very short. Those are at most about 1e-5 pixels apart where
  // they cross, so rounding their endpoints is enough.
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

}  // namespace IntersectUtils

}  // namespace flbool
