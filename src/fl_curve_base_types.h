// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#pragma once

#include <cstddef>

#include "fl_geometry.h"

namespace flbool {

enum class PathCmd { MOVE_TO, QUAD_TO };

struct TimeRange {
  double t0 = 0.0;
  double t1 = 1.0;
};

/// An operation is always between two paths
inline constexpr size_t kPathCount = 2;

/// Refers to an original curve, or to a part of it
struct PathCookie {
  int m_path_id = -1;      ///< Index to original path
  int m_curve_index = -1;  ///< Index to curve within path

  TimeRange m_time_range;  ///< Part of the curve

  bool m_reverse = false;  ///< Cookie may refer to the reverse of the original
};

struct CoordsWithT {
  constexpr CoordsWithT(PathCmd cmd, Point p0, Point p1, double t) noexcept
      : m_cmd(cmd), m_p0(p0), m_p1(p1), m_t(t) {}

  [[nodiscard]] inline Point c0() const { return m_p0; }
  [[nodiscard]] inline Point pn() const { return m_p1; }

  [[nodiscard]] static inline constexpr CoordsWithT move_to(Point pt,
                                                            double t) noexcept {
    return CoordsWithT(PathCmd::MOVE_TO, Point{}, pt, t);
  }

  [[nodiscard]] static inline constexpr CoordsWithT quad_to(Point c0,
                                                            Point pt,
                                                            double t) noexcept {
    return {PathCmd::QUAD_TO, c0, pt, t};
  }

  PathCmd m_cmd;
  Point m_p0;
  Point m_p1;
  double m_t;
};

}  // namespace flbool
