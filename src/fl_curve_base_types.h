// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#pragma once

#include <cstddef>
#include <tuple>
#include <utility>

#include "fl_geometry.h"

namespace flbool {

enum class PathCmd {
  NO_OP = 0,
  MOVE_TO = 2,
  LINE_TO = 3,
  QUAD_TO = 4,
  CUBIC_TO = 5,
  CLOSE = 6,
};

enum class CurveCmd { NO_OP, LINE, QUAD, CUBIC, COOKIE };

struct TimeRange {
  double t0 = 0.0;
  double t1 = 1.0;
};

/// Index
struct IndexPair {
  bool operator==(const IndexPair &other) const {
    return m_index == other.m_index && m_sub_index == other.m_sub_index;
  }
  bool operator!=(const IndexPair &other) const { return !operator==(other); }
  bool operator<(const IndexPair &other) const {
    return std::tie(m_index, m_sub_index) <
           std::tie(other.m_index, other.m_sub_index);
  }

  int m_index = -1;
  int m_sub_index = -1;
};

/// Interval between two numbers.
///
/// Should never create end < start
class IntegralInterval {
public:
  IntegralInterval() noexcept : m_start(0), m_end(0) {}

  explicit IntegralInterval(size_t singleValue) noexcept
      : m_start(singleValue), m_end(singleValue + 1) {}

  explicit IntegralInterval(size_t start, size_t end) noexcept
      : m_start(start), m_end(end) {
    if (m_start > m_end) {
      std::swap(m_start, m_end);
    }
  }

  bool operator==(const IntegralInterval &other) const {
    return m_start == other.m_start && m_end == other.m_end;
  }
  bool operator!=(const IntegralInterval &other) const {
    return m_start != other.m_start || m_end != other.m_end;
  }

  [[nodiscard]] inline bool is_empty() const { return m_start == m_end; }

  [[nodiscard]] inline size_t start() const { return m_start; }
  [[nodiscard]] inline size_t end() const { return m_end; }

  [[nodiscard]] inline size_t size() const { return m_end - m_start; }

  size_t m_start;
  size_t m_end;
};

/// Cookie points to edges or edge sub ranges
///
/// A curve may be split many times at different parts of the algorithm. These
/// indicies keep track of which one to point to.
///
/// This class is somewhat idiosyncratic to the edge_store
struct PathCookie {
  int m_path_id = -1;      ///< Index to original path
  int m_curve_index = -1;  ///< Index to curve within path
  IndexPair m_split_index; ///< If a curve is split, points to which split (two
                           ///< levels of split)

  TimeRange m_time_range; ///< Points to time range within a curve referenced
                          ///< by indicies above

  bool m_reverse = false; ///< Cookie may refer to the reverse of the original
};

/// When flattening a curve, this will combine the point and time at the split
struct CoordWithT {
  Point pt;
  double t;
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

  [[nodiscard]] static inline constexpr CoordsWithT line_to(Point pt,
                                                            double t) noexcept {
    return {PathCmd::LINE_TO, {}, pt, t};
  }

  [[nodiscard]] static inline constexpr CoordsWithT quad_to(Point c0, Point pt,
                                                            double t) noexcept {
    return {PathCmd::QUAD_TO, c0, pt, t};
  }

  PathCmd m_cmd;
  Point m_p0;
  Point m_p1;
  double m_t;
};

} // namespace flbool
