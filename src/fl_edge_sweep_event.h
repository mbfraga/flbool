// Copyright (C) 2026 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#pragma once

#include "fl_assert.h"
#include "fl_bezier.h"
#include "fl_curve_base_types.h"
#include "fl_geometry.h"

namespace flbool::StableSnapRound {

/// Start or end of a rounded edge
struct SweepEvent {
  /// Not needed, but creating the queue is measurably slower without it
  SweepEvent(const Segment &segment,
             const PathCookie &cookie,
             int key,
             int winding,
             bool isLeft,
             bool reverse)
      : m_segment(segment),
        m_cookie(cookie),
        m_key(key),
        m_winding(winding),
        m_left(isLeft),
        m_original_is_reverse(reverse) {}

  /// Creates the event at the start of `seg`, or at its end if `reverse`. Does
  /// not perform sanity checks (e.g., if segment is point)
  [[nodiscard]] static SweepEvent create_event(const Segment &seg,
                                               const PathCookie &cookie,
                                               int key,
                                               bool reverse) {
    FL_ASSERT(!equals(seg.p0(), seg.pn()));
    auto ptLT = lexicographically_less(seg.p0(), seg.pn());
    const int wind = ptLT ? 1 : -1;
    return {reverse ? seg.reversed() : seg,
            cookie,
            key,
            wind,
            ptLT != reverse,
            reverse};
  }

  [[nodiscard]] inline bool event_segment_equals(const SweepEvent &b) const {
    return equals(m_segment.m_p0, b.m_segment.m_p0) &&
           equals(m_segment.m_p1, b.m_segment.m_p1);
  }

  [[nodiscard]] inline Point event_p0() const { return m_segment.p0(); }
  [[nodiscard]] inline Point event_p1() const { return m_segment.pn(); }

  [[nodiscard]] inline int key() const { return m_key; }

  /// Side of the line from `p0` through `p1` that `p` is on: -1, 0 or 1, with
  /// the sign of `signed_area`.
  ///
  /// Swapping `p1` and `p` always gives the opposite, which sorting relies on.
  /// So this compares the products, instead of subtracting them: compilers may
  /// turn that into a fused multiply-add, which only rounds one of them. Then
  /// equal segments are before each other, and `std::sort` reads out of bounds.
  ///
  /// There is no epsilon. It would have to scale with the snap rounding grid,
  /// or segments on a fine grid end up in the wrong order.
  [[nodiscard]] static int side_of(Point p0, Point p1, Point p) {
    const auto v1 = p1 - p0;
    const auto v2 = p - p0;
    const double a = v1.x * v2.y;
    const double b = v1.y * v2.x;
    return int(a > b) - int(a < b);
  }

  struct QueueCompare {
    bool operator()(const SweepEvent &lhs, const SweepEvent &rhs) const {
      if (lhs.m_segment.m_p0.x != rhs.m_segment.m_p0.x) {
        // Sort by `x`
        return lhs.m_segment.m_p0.x < rhs.m_segment.m_p0.x;
      }

      if (lhs.m_segment.m_p0.y != rhs.m_segment.m_p0.y) {
        // Same `x`, sort by `y`
        return lhs.m_segment.m_p0.y < rhs.m_segment.m_p0.y;
      }

      if (lhs.m_left != rhs.m_left) {
        // Same `y`, sort `!left` before `left`
        return !lhs.m_left;
      }

      // Same point, sort by angle. Equal segments are on the same line, and are
      // sorted by path, which `sweep_lines` relies on, and then by the order of
      // the curves. Keys alone do not sort by path, see `CurvePart`.
      const int side =
          side_of(lhs.m_segment.m_p0, lhs.m_segment.m_p1, rhs.m_segment.m_p1);
      if (side == 0) {
        const int lhsPath = lhs.m_cookie.m_path_id;
        const int rhsPath = rhs.m_cookie.m_path_id;
        return lhsPath != rhsPath ? lhsPath < rhsPath : lhs.m_key < rhs.m_key;
      }
      return lhs.m_left ? side > 0 : side < 0;
    }
  };

  struct StatusCompare {
    bool operator()(const SweepEvent &lhs, const SweepEvent &rhs) const {
      if (&lhs == &rhs) {
        return false;
      }

      if (lhs.m_segment.m_p0.x == rhs.m_segment.m_p0.x &&
          lhs.m_segment.m_p0.y == rhs.m_segment.m_p0.y) {
        if (lhs.m_segment.m_p1.x == rhs.m_segment.m_p1.x &&
            lhs.m_segment.m_p1.y == rhs.m_segment.m_p1.y) {
          // Segments are equal
          return false;
        } else {
          // Same left point
          return side_of(lhs.m_segment.m_p0, lhs.m_segment.m_p1,
                         rhs.m_segment.m_p1) > 0;
        }
      } else {
        if (QueueCompare{}(lhs, rhs)) {
          // `e1` is left of `e2`
          return side_of(lhs.m_segment.m_p0, lhs.m_segment.m_p1,
                         rhs.m_segment.m_p0) > 0;
        } else {
          // `e2` is left of `e1`
          return side_of(rhs.m_segment.m_p0, rhs.m_segment.m_p1,
                         lhs.m_segment.m_p0) < 0;
        }
      }
    }
  };

  Segment m_segment;
  PathCookie m_cookie;
  int m_key;
  int m_winding;               ///< Used externally when calculating inc/out
  bool m_left;                 ///< Whether this is the left version
  bool m_original_is_reverse;  ///< If true, original is reverse version
};

}  // namespace flbool::StableSnapRound
