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

namespace flbool {

namespace IntersectUtils {

/// Returns the point where two segments cross, in snap rounding pixels.
///
/// Only meant for finding pixels to split at. The endpoints of all segments are
/// pixels already, so crossings at or very near an endpoint may be missed. For
/// the same reason there is no result for parallel segments, even if they
/// overlap.
[[nodiscard]] inline std::optional<Point> intersection_between_segments(
    const Segment &a,
    const Segment &b) {
  if (equals(a.p0(), b.p0()) || equals(a.p0(), b.pn()) ||
      equals(a.pn(), b.p0()) || equals(a.pn(), b.pn())) {
    // They can only meet at the shared endpoint, or overlap
    return std::nullopt;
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
