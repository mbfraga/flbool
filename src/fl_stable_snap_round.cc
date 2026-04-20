// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#include "fl_stable_snap_round.h"
#include "fl_intersect_util.h"

#include <set>

namespace flbool {

namespace priv {

struct PixelIntersection {
  Point mPoint;
  double mMin = 0;
  double mMax = 0;
};

struct IndexedSegment {
  Segment mSegment;
  int mIndex = -1;
};

struct IndexedSweepInfo {
  static constexpr bool kUseWinding = false;
  using EdgeData = int;
  using EdgeType = IndexedSegment;

  static const Segment &segment(const EdgeType &original) {
    return original.mSegment;
  }

  static EdgeData data(const EdgeType &original) { return original.mIndex; }
  static int winding(const EdgeType &original) { return 1; }
};

using IndexedSweepEvent = EdgeSweepEvent<IndexedSweepInfo>;

static std::vector<IndexedSweepEvent>
create_intersection_queue(const std::vector<SubSegRef> &lvl1_segments) {
  std::vector<IndexedSweepEvent> events;

  int ct = 0;
  for (const auto &s : lvl1_segments) {
    if (const auto &seg = s.mSegment.segment(); !seg.is_point()) {
      auto ptsLT = lexicographically_less(seg.p0(), seg.pn());
      events.push_back(IndexedSweepEvent(seg, ct, false, ptsLT, ct, 0));
      events.push_back(IndexedSweepEvent(seg, ct, true, !ptsLT, ct, 0));
    }
    ++ct;
  }

  std::sort(events.begin(), events.end(),
            SimpleEdgeSweep::QueueCompare<IndexedSweepEvent>{});
  return events;
}

static inline void write_segment_intersections_to(const Segment &s1,
                                                  const Segment &s2,
                                                  std::vector<Point> &output) {
  if (auto pt = IntersectUtils::intersection_between_segments(s1, s2)) {
    output.push_back(*pt);
  }
  return;
}

static std::vector<Point> create_intersections(EdgeStore &edgeStore) {
  std::vector<Point> intersections;

  auto queue = create_intersection_queue(edgeStore.level1_segments());

  // TODO: can we replace this with something else?
  auto status = std::set<IndexedSweepEvent, IndexedSweepEvent::StatusCompare>();

  const auto &splitSegments = edgeStore.level1_segments();

  for (const auto &qe : queue) {
    if (qe.m_left) {
      for (const auto &se : status) {
        const auto &aIndex = size_t(qe.key());
        const auto &bIndex = size_t(se.key());
        const auto &a = splitSegments[aIndex];
        const auto &b = splitSegments[bIndex];

        auto maybeLineA = a.mSegment.as_line();
        auto maybeLineB = b.mSegment.as_line();

        if (maybeLineA && maybeLineB) {
          write_segment_intersections_to(*maybeLineA, *maybeLineB,
                                         intersections);
        } else if (maybeLineA || maybeLineB) {
          auto line = maybeLineA ? maybeLineA : maybeLineB;
          const auto &quadIndex = maybeLineA ? bIndex : aIndex;
          const auto &quadSource = maybeLineA ? b : a;
          auto quad = quadSource.mSegment.as_monotonic_quad();

          if (auto pts = IntersectUtils::intersectQuadWithSegment(*quad, *line);
              pts.empty() ||
              (pts.size() == 1 && (epsilon_equals(pts.front(), quad->p0()) ||
                                   epsilon_equals(pts.front(), quad->pn())))) {
            continue;
          }

          auto segInfo = edgeStore.split_and_cache_quad_at(quadIndex);
          if (!segInfo) {
            FL_ASSERT(false);
            continue;
          }

          for (auto i = segInfo->mInterval.m_start; i < segInfo->mInterval.m_end;
               ++i) {
            const auto &seg = edgeStore.get_split_segment_at(i);
            if (!seg || !seg->mSegment.is_line()) {
              FL_ASSERT(false);
              continue;
            }
            write_segment_intersections_to(*line, *seg->mSegment.as_line(),
                                           intersections);
          }
        } else {
          auto quadA = a.mSegment.as_monotonic_quad();
          auto quadB = b.mSegment.as_monotonic_quad();

          // check if quads or the reverse of one are equal (maybe put this into
          // the quad calculation (or lineormonoquad)
          if (epsilon_equals(quadA->p1(), quadB->p1()) &&
              ((epsilon_equals(quadA->p0(), quadB->p0()) &&
                epsilon_equals(quadA->pn(), quadB->pn())) ||
               (epsilon_equals(quadA->p0(), quadB->pn()) &&
                epsilon_equals(quadA->pn(), quadB->p0())))) {
            // SAME CURVE
            // TODO: in the future it may be good to deduplicate duplicated
            // edges
            continue;
          }

          // TODO cache?
          auto ba = Rect::make_from_corners(quadA->p0(), quadA->pn());
          auto bb = Rect::make_from_corners(quadB->p0(), quadB->pn());

          if (!ba.intersects(bb)) {
            continue;
          }

          auto segInfoA = edgeStore.split_and_cache_quad_at(aIndex);
          auto segInfoB = edgeStore.split_and_cache_quad_at(bIndex);

          if (!segInfoA || !segInfoB) {
            FL_ASSERT(false);
            continue;
          }

          for (auto i = segInfoA->mInterval.m_start;
               i < segInfoA->mInterval.m_end; ++i) {
            const auto &segA = edgeStore.get_split_segment_at(i);
            if (!segA || !segA->mSegment.is_line()) {
              FL_ASSERT(false);
              continue;
            }
            for (auto j = segInfoB->mInterval.m_start;
                 j < segInfoB->mInterval.m_end; ++j) {
              const auto &segB = edgeStore.get_split_segment_at(j);
              if (!segB || !segB->mSegment.is_line()) {
                FL_ASSERT(false);
                continue;
              }
              write_segment_intersections_to(*segA->mSegment.as_line(),
                                             *segB->mSegment.as_line(),
                                             intersections);
            }
          }
        }
      }

      // Add to sweepline
      status.insert(qe);
    } else {
      // Remove from sweepline
      if (auto f = status.find(qe); f != status.end()) {
        status.erase(f);
      } else {
        // "SnapRound2: Status event not found";
        FL_ASSERT(false, "Failed to find left side of edge. Sometimes this can "
                         "happen if you allow lines that reduce to points");
      }
    }
  }

  return intersections;
}

static inline std::optional<std::pair<double, double>>
intersect_segment_with_pixel(const Point &p0, const Point &p1, const Point &p) {
  // Pixel bounds
  const auto x0 = p.x - 0.5;
  const auto y0 = p.y - 0.5;
  const auto x1 = p.x + 0.5;
  const auto y1 = p.y + 0.5;

  if ((p0.x < x0 && p1.x < x0) || (p0.y < y0 && p1.y < y0) ||
      (p0.x > x1 && p1.x > x1) || (p0.y > y1 && p1.y > y1)) {
    // Quick reject: Both points on the same side of pixel (while not touching)
    return {};
  }

  // Slab method
  const auto dx = p1.x - p0.x;
  const auto dy = p1.y - p0.y;

  auto t0x = (x0 - p0.x) / dx;
  auto t1x = (x1 - p0.x) / dx;
  auto t0y = (y0 - p0.y) / dy;
  auto t1y = (y1 - p0.y) / dy;

  if (dx == 0) {
    if (p0.x == x1) {
      return {};
    }

    t0x = t0y;
    t1x = t1y;
  }

  if (dy == 0) {
    if (p0.y == y1) {
      return {};
    }

    t0y = t0x;
    t1y = t1x;
  }

  const auto min = std::max(std::min(t0x, t1x), std::min(t0y, t1y));
  const auto max = std::min(std::max(t0x, t1x), std::max(t0y, t1y));

  std::optional<std::pair<double, double>> result;

  if (min == max) {
    // Intersection on corner points
    const auto p = lerp(p0, p1, min);

    // Only accept left bottom corner
    if (p.x == x0 && p.y == y0) {
      result = {min, max};
    }
  } else if (min < max) {
    if (min >= 0 && min <= 1) {
      result = {min, max};
    } else if (max >= 0 && max <= 1) {
      // Include min as tiebreaker
      result = {max, min};
    }
  }

  return result;
}

inline static std::vector<PixelIntersection>
pixel_intersections(Point p0, Point p1, const std::vector<PointI> &pixel,
                    double k) {
  std::vector<PixelIntersection> result;

  [[maybe_unused]] auto bb =
      Rect::make_from_corners(p0, p1).adjusted(-k, -k, k, k);

  for (const auto &pI : pixel) {
    auto p = Point{double(pI.x), double(pI.y)};
    if (epsilon_equals(p0, p) || epsilon_equals(p1, p)) {
      // Skip if pixel is an endpoint
      continue;
    }
    if (!bb.containsPoint(p)) {
      continue;
    }

    if (const auto parameter = priv::intersect_segment_with_pixel(p0, p1, p)) {
      result.push_back({p, parameter->first, parameter->second});
    }
  }

  return result;
}

inline void sort_by_parameter(std::vector<PixelIntersection> &intersections) {
  std::sort(intersections.begin(), intersections.end(),
            [](const PixelIntersection &lhs, const PixelIntersection &rhs) {
              if (lhs.mMin != rhs.mMin) {
                return lhs.mMin < rhs.mMin;
              } else {
                if (lhs.mMax == rhs.mMax) {
                  // TODO LOG "Max parameter values are equal";
                }
                return lhs.mMax < rhs.mMax;
              }
            });
}

inline void
add_sweep_event_pair(const Point &p0, const Point &p1, const PathCookie &cookie,
                     int key, double precision,
                     std::vector<StableSnapRound::SweepEvent> &output) {
  if (auto seg = Segment(p0 / precision, p1 / precision); !seg.is_point()) {
    auto ptLT = lexicographically_less(seg.p0(), seg.pn());
    int wind = ptLT ? 1 : -1;
    output.push_back(
        StableSnapRound::SweepEvent{seg, {cookie}, false, ptLT, key, wind});
    output.push_back(StableSnapRound::SweepEvent{
        std::move(seg), {cookie}, true, !ptLT, key, wind});
  }
}

template <typename T>
[[nodiscard]] static int
add_segment_candidate(int localCount, const Segment &urSeg,
                      const PathCookie &cookie, const Point &p0,
                      const Point &p1, const std::vector<PointI> &pins,
                      double precision, std::vector<T> &output) {
  if (equals(p0, p1)) {
    return localCount;
  }

  auto pinIntersections = priv::pixel_intersections(p0, p1, pins, precision);
  priv::sort_by_parameter(pinIntersections);

  auto p = p0;

  for (const auto &pi : pinIntersections) {
    // Check if the ursegment is on the same side as the rounded segment
    // note: with monotonic quads does this condition hold?
    const auto a1 = signed_area(urSeg.p0(), urSeg.pn(), pi.mPoint);
    const auto a2 = signed_area(p0, p1, pi.mPoint);

    if (a1 * a2 <= 0) {
      if (!equals(p, pi.mPoint)) {
        if constexpr (std::is_same_v<T, StableSnapRound::SweepEvent>) {
          add_sweep_event_pair(p, pi.mPoint, cookie, localCount++, precision,
                               output);
        } else {
          output.push_back(
              StableSnapRound::CookiedEdge{Segment{p, pi.mPoint}, cookie});
        }
      }
      p = pi.mPoint;
    }
  }

  if (!int_equals(p, p1)) {
    if constexpr (std::is_same_v<T, StableSnapRound::SweepEvent>) {
      add_sweep_event_pair(p, p1, cookie, localCount++, precision, output);
    } else {
      output.push_back(StableSnapRound::CookiedEdge{Segment{p, p1}, cookie});
    }
  }

  return localCount;
}

template <typename T>
static int process_segment(int localCount, const Segment &urSeg,
                           PathCookie cookie, const std::vector<PointI> &pins,
                           const std::vector<PointI> &magnets, double precision,
                           std::vector<T> &events) {
  const auto &p0 = round(urSeg.p0());
  const auto &p1 = round(urSeg.pn());

  if (int_equals(p0, p1)) {
    // we don't care about empty pins
    return localCount;
  }

  // Get intersections and sort by parameter
  auto magnetIntersections =
      priv::pixel_intersections(urSeg.p0(), urSeg.pn(), magnets, precision);
  priv::sort_by_parameter(magnetIntersections);

  auto p = p0;

  for (const auto &mi : magnetIntersections) {
    cookie.m_time_range.t1 = (mi.mMin + mi.mMax) / 2.0;
    localCount = priv::add_segment_candidate(
        localCount, urSeg, cookie, p, mi.mPoint, pins, precision, events);

    std::swap(cookie.m_time_range.t0, cookie.m_time_range.t1);
    // Advance to next magnet
    p = mi.mPoint;
  }

  cookie.m_time_range.t1 = 1.0;

  // Final segment
  localCount = priv::add_segment_candidate(localCount, urSeg, cookie, p, p1,
                                           pins, precision, events);
  return localCount;
}

} // namespace priv

StableSnapRound::Result StableSnapRound::run_partial(EdgeStore &edgeStore,
                                                     double precision) {
  Result result;

  auto intersections = priv::create_intersections(edgeStore);

  // TODO: after this usage, I think we can throw away the pixels...no reason to
  // copy them here
  auto pixels = edgeStore.pixel_set();

  for (const auto &intersection : intersections) {
    auto pt = round(intersection);
    pixels.m_magnets.push_back(PointI(int64_t(pt.x), int64_t(pt.y)));
  }

  // Maybe instead of sort + merge + divide, merge + divide can be done in
  // one go?
  SnapRoundPixels::sortAndPrune(pixels);
  result.m_magnets = pixels.m_magnets;
  result.m_pins = pixels.m_pins;
  result.m_intersections = std::move(intersections);
  return result;
}

std::vector<StableSnapRound::SweepEvent>
StableSnapRound::create_sweep_event_queue(const Result &partialResult,
                                          const EdgeStore &edgeStore,
                                          double precision) {
  std::vector<SweepEvent> result;

  int ct = 0;

  // If we want to parallelize this, we need to modify the backstore since a
  // segment may get split at any time.

  for (const auto &segSplit : edgeStore.level1_segments()) {
    if (segSplit.mInterval.is_empty()) {
      auto maybeLine = segSplit.mSegment.as_line();
      ct = priv::process_segment(
          ct, maybeLine ? *maybeLine : segSplit.mSegment.segment(),
          segSplit.mCookie, partialResult.m_pins, partialResult.m_magnets,
          precision, result);
    } else {
      for (auto i = segSplit.mInterval.start(); i < segSplit.mInterval.end();
           ++i) {
        auto subSeg = edgeStore.get_split_segment_at(i);
        if (!subSeg || !subSeg->mSegment.is_line()) {
          FL_ASSERT(false);
          continue;
        }
        ct = priv::process_segment(ct, *subSeg->mSegment.as_line(),
                                   subSeg->mCookie, partialResult.m_pins,
                                   partialResult.m_magnets, precision, result);
      }
    }
  }

  std::sort(result.begin(), result.end(), SweepEvent::QueueCompare{});
  return result;
}

} // namespace flbool
