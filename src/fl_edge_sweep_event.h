// Copyright (C) 2026 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#pragma once

#include "fl_bezier.h"
#include "fl_geometry.h"

#include <vector>

namespace flbool {

template <typename EdgeInfo> struct EdgeSweepEvent {
  static constexpr bool kUseWinding = EdgeInfo::kUseWinding;
  using Data = typename EdgeInfo::EdgeData;

  // TODO I know, inconsistent private--remove later
private:
  // populates edge sweep. Assumes segment is already reversed
  EdgeSweepEvent(const Segment &segment, const Data &data, bool reverse,
                 bool isLeft, int key, int wind = 0)
      : m_segment(segment), m_data(data), m_key(key), m_winding(wind),
        m_left(isLeft), m_original_is_reverse(reverse) {}

public:
  /// Creates the event at the start of `seg`, or at its end if `reverse`. Does
  /// not perform sanity checks (e.g., if segment is point)
  [[nodiscard]] static EdgeSweepEvent create_event(const Segment &seg,
                                                   const Data &data, int key,
                                                   bool reverse) {
    FL_ASSERT(!seg.is_point());
    auto ptLT = lexicographically_less(seg.p0(), seg.pn());
    int wind = 0;
    if constexpr (kUseWinding) {
      wind = ptLT ? 1 : -1;
    }
    return {reverse ? seg.reversed() : seg, data, reverse, ptLT != reverse, key,
            wind};
  }

  /// Creates both events of `seg` into `out`
  static void create_event_pair(const Segment &seg, const Data &data, int key,
                                std::vector<EdgeSweepEvent> &out) {
    out.push_back(create_event(seg, data, key, false));
    out.push_back(create_event(seg, data, key, true));
  }

  [[nodiscard]] inline bool
  event_segment_equals(const EdgeSweepEvent &b) const {
    return equals(m_segment.m_p0, b.m_segment.m_p0) &&
           equals(m_segment.m_p1, b.m_segment.m_p1);
  }

  [[nodiscard]] inline bool orig_segment_equals(const EdgeSweepEvent &b) const {
    if (m_original_is_reverse != b.m_original_is_reverse) {
      return equals(m_segment.m_p0, b.m_segment.m_p1) &&
             equals(m_segment.m_p1, b.m_segment.m_p0);
    }

    return event_segment_equals(b);
  }

  [[nodiscard]] inline Point event_p0() const { return m_segment.p0(); }
  [[nodiscard]] inline Point event_p1() const { return m_segment.pn(); }

  [[nodiscard]] inline int key() const { return m_key; }

  struct QueueCompare {
    bool operator()(const EdgeSweepEvent &lhs,
                    const EdgeSweepEvent &rhs) const {

      // const Point lp = lhs.m_left ? lhs.event_p0() : lhs.event_p1();
      // const Point rp = rhs.m_left ? rhs.event_p0() : rhs.event_p1();

      // if (lp.x != rp.x) {
      //   return lp.x < rp.x;
      // }

      // if (lp.y != rp.y) {
      //   return lp.y < rp.y;
      // }

      // if (lhs.m_left != rhs.m_left) {
      //   return !lhs.m_left;
      // }

      // if (lhs.m_left) {
      //     // Same left point
      //     auto sa = signed_area(lhs.m_segment.m_p1, lhs.m_segment.m_p0,
      //                           rhs.m_segment.m_p1);
      //     if (epsilon_equals(sa, 0.0)) {
      //         // Same right point -- let's prioritize the source of the curve
      //         // todo
      //         return lhs.m_key <
      //                rhs.m_key; //< We can do better than this. Lets get path
      //                id
      //     }
      //     return sa < 0;
      // } else {
      //     // Same right point
      //     auto sa = signed_area(lhs.m_segment.m_p0, lhs.m_segment.m_p1,
      //                           rhs.m_segment.m_p1);
      //     if (epsilon_equals(sa, 0.0)) {
      //         // Same right point -- let's prioritize the source of the curve
      //         return lhs.m_key <
      //                rhs.m_key; //< We can do better than this. Lets get path
      //                id
      //     }
      //     return sa < 0;
      // }

      // // // Segments start at same point, sort by slope
      // // auto sa = signed_area(lhs.m_segment.p0(), lhs.m_segment.pn(),
      // //                       rhs.m_segment.pn());
      // // if (sa != 0) {
      // //   return sa > 0;
      // // }

      // return lhs.m_key < rhs.m_key;

      // old

      // Areas are compared with 0 exactly. An epsilon would have to scale with the
      // snap rounding grid, or segments on a fine grid end up in the wrong order.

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

      if (lhs.m_left) {
        // Same left point
        auto sa = signed_area(lhs.m_segment.m_p1, lhs.m_segment.m_p0,
                              rhs.m_segment.m_p1);
        if (sa == 0.0) {
          // Same right point -- let's prioritize the source of the curve
          // todo
          return lhs.m_key <
                 rhs.m_key; //< We can do better than this. Lets get path id
        }
        return sa < 0;
      } else {
        // Same right point
        auto sa = signed_area(lhs.m_segment.m_p0, lhs.m_segment.m_p1,
                              rhs.m_segment.m_p1);
        if (sa == 0.0) {
          // Same right point -- let's prioritize the source of the curve
          return lhs.m_key <
                 rhs.m_key; //< We can do better than this. Lets get path id
        }
        return sa < 0;
      }

      return false;
    }
  };

  struct StatusCompare {
    bool operator()(const EdgeSweepEvent &lhs,
                    const EdgeSweepEvent &rhs) const {
      if (&lhs == &rhs) {
        return false;
      }

      if constexpr (kUseWinding) {
        if (lhs.m_segment.m_p0.x == rhs.m_segment.m_p0.x &&
            lhs.m_segment.m_p0.y == rhs.m_segment.m_p0.y) {
          if (lhs.m_segment.m_p1.x == rhs.m_segment.m_p1.x &&
              lhs.m_segment.m_p1.y == rhs.m_segment.m_p1.y) {
            // Segments are equal
            return false;
          } else {
            // Same left point
            return signed_area(lhs.m_segment.m_p1, lhs.m_segment.m_p0,
                               rhs.m_segment.m_p1) < 0;
          }
        } else {
          if (QueueCompare{}(lhs, rhs)) {
            // `e1` is left of `e2`
            return signed_area(lhs.m_segment.m_p1, lhs.m_segment.m_p0,
                               rhs.m_segment.m_p0) < 0;
          } else {
            // `e2` is left of `e1`
            return signed_area(rhs.m_segment.m_p0, rhs.m_segment.m_p1,
                               lhs.m_segment.m_p0) < 0;
          }
        }
      } else {
        return lhs.m_key < rhs.m_key;
      }
    }
  };

  Segment m_segment;
  Data m_data;
  int m_key;
  int m_winding;              ///< Used externally when calculating inc/out
  bool m_left;                ///< Whether this is the left version
  bool m_original_is_reverse; ///< If true, original is reverse version
};

} // namespace flbool
