// Copyright (C) 2026 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#pragma once

#include "fl_bezier.h"
#include "fl_geometry.h"

#include <algorithm>
#include <vector>

namespace flbool {

namespace SimpleEdgeSweep {

template <typename EvT> struct QueueCompare {
  bool operator()(const EvT &lhs, const EvT &rhs) const {
    if (!epsilon_equals(lhs.p0().x, rhs.p0().x)) {
      return lhs.m_segment.p0().x < rhs.m_segment.p0().x;
    }

    if (!epsilon_equals(lhs.m_segment.p0().y, rhs.m_segment.p0().y)) {
      return lhs.m_segment.p0().y < rhs.m_segment.p0().y;
    }

    if (lhs.m_left != rhs.m_left) {
      // Same `y`, sort `!left` before `left` -- this is a bit unintuitive, but
      // you want to make sure you start events before you close others
      return !lhs.m_left;
    }

    return false;
  }
};

template <typename EvT> struct StatusCompare {
  bool operator()(const EvT &lhs, const EvT &rhs) const {
    return lhs.mKey < rhs.mKey;
  }
};

} // namespace SimpleEdgeSweep

template <typename EdgeInfo> struct EdgeSweepEvent {
  static constexpr bool kUseWinding = EdgeInfo::kUseWinding;
  using Data = EdgeInfo::EdgeData;
  using SourceEdge = EdgeInfo::EdgeType;

  EdgeSweepEvent(const Segment &originalSegment, const Data &data, bool reverse,
                 bool isLeft, int key, int wind = 0)
      : m_left(isLeft), m_original_is_reverse(reverse),
        m_segment(reverse ? originalSegment.reversed() : originalSegment),
        m_data(data), m_key(key), m_winding(wind) {}

  [[nodiscard]] inline bool ev_segment_equals(const EdgeSweepEvent &b) const {
    return equals(event_p0(), b.event_p0()) && equals(event_p1(), b.event_p1());
  }

  [[nodiscard]] inline bool orig_segment_equals(const EdgeSweepEvent &b) const {
    if (m_original_is_reverse == b.m_original_is_reverse) {
      return equals(event_p0(), b.event_p0()) &&
             equals(event_p1(), b.event_p1());
    }
    return equals(event_p0(), b.event_p1()) && equals(event_p1(), b.event_p0());
  }

  [[nodiscard]] inline Segment original_segment() const {
    return m_original_is_reverse ? m_segment.reversed() : m_segment;
  }

  [[nodiscard]] inline Point original_p0() const {
    return m_original_is_reverse ? m_segment.pn() : m_segment.p0();
  }
  [[nodiscard]] inline Point original_p1() const {
    return m_original_is_reverse ? m_segment.p0() : m_segment.pn();
  }

  [[nodiscard]] inline Point event_p0() const { return m_segment.p0(); }
  [[nodiscard]] inline Point event_p1() const { return m_segment.pn(); }
  [[nodiscard]] inline Point p0() const { return m_segment.p0(); }
  [[nodiscard]] inline Point p1() const { return m_segment.pn(); }

  [[nodiscard]] int key() const { return m_key; }

  struct QueueCompare {
    bool operator()(const EdgeSweepEvent &lhs,
                    const EdgeSweepEvent &rhs) const {
      if (!epsilon_equals(lhs.m_segment.m_p0.x, rhs.m_segment.m_p0.x)) {
        // Sort by `x`
        return lhs.m_segment.m_p0.x < rhs.m_segment.m_p0.x;
      }

      if (!epsilon_equals(lhs.m_segment.m_p0.y, rhs.m_segment.m_p0.y)) {
        // Same `x`, sort by `y`
        return lhs.m_segment.m_p0.y < rhs.m_segment.m_p0.y;
      }

      if (lhs.m_left != rhs.m_left) {
        // Same `y`, sort `!left` before `left`
        return !lhs.m_left;
      }

      if constexpr (kUseWinding) {
        if (lhs.m_left) {
          // Same left point
          auto sa = signed_area(lhs.m_segment.m_p1, lhs.m_segment.m_p0,
                                rhs.m_segment.m_p1);
          if (epsilon_equals(sa, 0.0)) {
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
          if (epsilon_equals(sa, 0.0)) {
            // Same right point -- let's prioritize the source of the curve
            return lhs.m_key <
                   rhs.m_key; //< We can do better than this. Lets get path id
          }
          return sa < 0;
        }
      }

      return false;
    }
  };

  struct StatusCompare {
    bool operator()(const EdgeSweepEvent &lhs,
                    const EdgeSweepEvent &rhs) const {
      if constexpr (kUseWinding) {
        if (epsilon_equals(lhs.m_segment.m_p0, rhs.m_segment.m_p0)) {
          if (epsilon_equals(lhs.m_segment.m_p1, rhs.m_segment.m_p1)) {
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

  static std::vector<EdgeSweepEvent>
  createQueue(const std::vector<SourceEdge> &originals) {
    std::vector<EdgeSweepEvent> events;

    int ct = 0;
    for (const auto &s : originals) {
      if (const auto &seg = EdgeInfo::segment(s); !seg.isPoint()) {
        auto ptsLT = lexicographicallyLess(seg.p0(), seg.pn());
        const auto &data = EdgeInfo::data(s);

        int wind = 0;
        if constexpr (kUseWinding) {
          wind = ptsLT ? EdgeInfo::winding(s) : -EdgeInfo::winding(s);
        }
        events.push_back(EdgeSweepEvent(seg, data, false, ptsLT, ct, wind));
        events.push_back(EdgeSweepEvent(seg, data, true, !ptsLT, ct, wind));
      }
      ++ct;
    }

    std::sort(events.begin(), events.end(), QueueCompare{});
    return events;
  }

  bool m_left;                ///< Whether this is the left version
  bool m_original_is_reverse; ///< If true, original is reverse version
  Segment m_segment;
  Data m_data;
  int m_key;
  int m_winding;
};

} // namespace flbool
