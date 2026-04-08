// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#pragma once

#include <vector>

#include "fl_bezier.h"
#include "fl_curve_base_types.h"
#include "fl_geometry.h"

namespace flbool {

namespace StableSnapRound {

struct Result {
  enum class State : std::uint8_t { EMPTY, PARTIAL, FULL };

  State m_state;
  std::vector<Point> m_pins;
  std::vector<Point> m_magnets;
  std::vector<Point> m_intersections;
  double m_precision = 0.0;
};

struct CookiedEdge {
  Segment m_segment;
  PathCookie m_cookie;
};

}  // namespace StableSnapRound

}  // namespace flbool
