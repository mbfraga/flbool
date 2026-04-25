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

struct SimpleQueueCompare {
  bool operator()(const IndexedSweepEvent &lhs,
                  const IndexedSweepEvent &rhs) const {
    if (lhs.event_p0().x != rhs.event_p0().x) {
      return lhs.event_p0().x < rhs.event_p0().x;
    }

    if (lhs.event_p0().y != rhs.event_p0().y) {
      return lhs.event_p0().y < rhs.event_p0().y;
    }

    if (lhs.m_left != rhs.m_left) {
      // Same `y`, sort `!left` before `left` -- this is a bit unintuitive, but
      // you want to make sure you start events before you close others
      return !lhs.m_left;
    }

    return lhs.m_key < rhs.m_key;
  }
};

static std::vector<IndexedSweepEvent>
create_intersection_queue(const std::vector<SubSegRef> &lvl1_segments) {
  std::vector<IndexedSweepEvent> events;

  int ct = 0;
  for (const auto &s : lvl1_segments) {
    if (const auto &seg = s.mSegment.segment(); !seg.is_point()) {
      IndexedSweepEvent::create_event_pair(seg, ct, ct, events);
    }
    ++ct;
  }

  std::sort(events.begin(), events.end(), SimpleQueueCompare{});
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

struct VerticalComparator {
  bool operator()(const IndexedSweepEvent &a,
                  const IndexedSweepEvent &b) const {
    if (a.m_key == b.m_key) {
      return false;
    }

    // Calculate y at the current sweep-line position
    double ya = a.m_segment.y_at_x(*m_current_x);
    double yb = b.m_segment.y_at_x(*m_current_x);

    if (std::abs(ya - yb) > 1e-12) {
      return ya < yb;
    }
    // Tie-breaker: use slope or key to keep the set stable
    return a.m_key < b.m_key;
  }

  double *m_current_x; // Pointer to a variable updated by the sweep loop
};

void intersect_split_segments(const SubSegRef &a, const SubSegRef &b,
                              EdgeStore &edgeStore,
                              std::vector<Point> &outputIntersections) {
  for (auto i = a.mInterval.m_start; i < a.mInterval.m_end; ++i) {
    const auto &segA = edgeStore.get_split_segment_at(i);
    if (!segA || !segA->mSegment.is_line()) {
      FL_ASSERT(false);
      continue;
    }
    for (auto j = b.mInterval.m_start; j < b.mInterval.m_end; ++j) {
      const auto &segB = edgeStore.get_split_segment_at(j);
      if (!segB || !segB->mSegment.is_line()) {
        FL_ASSERT(false);
        continue;
      }
      write_segment_intersections_to(*segA->mSegment.as_line(),
                                     *segB->mSegment.as_line(),
                                     outputIntersections);
    }
  }
}

void check_and_intersect(const IndexedSweepEvent &a_ev,
                         const IndexedSweepEvent &b_ev,
                         double flatten_tolerance, EdgeStore &edgeStore,
                         std::vector<Point> &outputIntersections) {

  // 1. Avoid self-intersection and redundant checks
  if (a_ev.m_key == b_ev.m_key) {
    return;
  }

  const auto &a = edgeStore.level1_segments()[size_t(a_ev.m_key)];
  const auto &b = edgeStore.level1_segments()[size_t(b_ev.m_key)];

  auto maybeLineA = a.mSegment.as_line();
  auto maybeLineB = b.mSegment.as_line();

  // 2. Case: Line vs Line
  if (maybeLineA && maybeLineB) {
    if (auto pt = IntersectUtils::intersection_between_segments(*maybeLineA,
                                                                *maybeLineB)) {
      outputIntersections.push_back(*pt);
    }
  }

  // 3. Case: Line vs Quad (or vice-versa)
  else if (maybeLineA || maybeLineB) {
    auto line = maybeLineA ? maybeLineA : maybeLineB;
    auto &quadSource = maybeLineA ? b : a;
    auto quad = quadSource.mSegment.as_monotonic_quad();

    auto pts = IntersectUtils::intersectQuadWithSegment(*quad, *line);
    for (size_t i = 0; i < pts.size(); ++i) {
      auto pt = pts.m_points[i];
      // Ignore intersections exactly at endpoints to avoid redundant pins
      if (!epsilon_equals(pt, quad->p0()) && !epsilon_equals(pt, quad->pn())) {
        outputIntersections.push_back(pt);
      }
    }
  }
  // 4. Case: Quad vs Quad
  // It is theoretically not hard to calculate intersections of quads, but we
  // still need split the edgeStore reference for future referencing
  else {
    // Quick bounding box reject before heavy math
    if (!a.mSegment.bounds().intersects(b.mSegment.bounds())) {
      return;
    }

    // Flatten quads and find intersections
    auto segInfoA = edgeStore.split_and_cache_quad_at(size_t(a_ev.m_key),
                                                      flatten_tolerance);
    auto segInfoB = edgeStore.split_and_cache_quad_at(size_t(b_ev.m_key),
                                                      flatten_tolerance);

    if (segInfoA && segInfoB) {
      intersect_split_segments(*segInfoA, *segInfoB, edgeStore,
                               outputIntersections);
    }
  }
}

static std::vector<Point> create_intersections(double flatten_tolerance,
                                               EdgeStore &edgeStore) {
  std::vector<Point> intersections;

  auto queue = create_intersection_queue(edgeStore.level1_segments());

  // TODO: can we replace this with something else?
  auto status = std::set<IndexedSweepEvent, IndexedSweepEvent::StatusCompare>();

  const auto &splitSegments = edgeStore.level1_segments();

  static constexpr bool kNewAlgo = false;
  if constexpr (kNewAlgo) {
    double current_x = 0.0;
    VerticalComparator comp{&current_x};

    for (const auto &qe : queue) {
      current_x = qe.event_p0().x; // Advance the sweep-line

      if (qe.m_left) {
        // 1. Insert and get position
        auto [it, inserted] = status.insert(qe);

        // 2. Check ONLY immediate neighbors
        // Above
        if (it != status.begin()) {
          check_and_intersect(*it, *std::prev(it), flatten_tolerance, edgeStore,
                              intersections);
        }
        // Below
        auto next = std::next(it);
        if (next != status.end()) {
          check_and_intersect(*it, *next, flatten_tolerance, edgeStore,
                              intersections);
        }
      } else {
        // 3. Before removing, check if the neighbors it leaves behind now touch
        auto it = status.find(qe);
        if (it != status.end()) {
          if (it != status.begin() && std::next(it) != status.end()) {
            check_and_intersect(*std::prev(it), *std::next(it),
                                flatten_tolerance, edgeStore, intersections);
          }
          status.erase(it);
        }
      }
    }

    return intersections;
  } else {
    // Super inefficient. There should be a smarter way to not go over all
    // actives every single time
    for (const auto &qe : queue) {
      if (qe.m_left) {
        for (const auto &se : status) {
          check_and_intersect(qe, se, flatten_tolerance, edgeStore,
                              intersections);
        }

        // Add to sweepline
        status.insert(qe);
      } else {
        // Remove from sweepline
        if (auto f = status.find(qe); f != status.end()) {
          status.erase(f);
        } else {
          // "SnapRound2: Status event not found";
          FL_ASSERT(false,
                    "Failed to find left side of edge. Sometimes this can "
                    "happen if you allow lines that reduce to points");
        }
      }
    }
  }

  return intersections;
}

static inline std::optional<std::pair<double, double>>
intersect_segment_with_pixel(const Point &p0, const Point &p1, const Point &p) {
  const double bounds[2][2] = {{p.x - 0.5, p.x + 0.5}, {p.y - 0.5, p.y + 0.5}};
  const double origin[2] = {p0.x, p0.y};
  const double delta[2] = {p1.x - p0.x, p1.y - p0.y};

  double tmin = 0.0;
  double tmax = 1.0;

  for (int i = 0; i < 2; ++i) {
    if (std::abs(delta[i]) < 1e-12) {
      // Parallel: reject if outside slab
      if (origin[i] < bounds[i][0] || origin[i] > bounds[i][1]) {
        return {};
      }
      // Inside slab: no constraint on t, continue
    } else {
      double invD = 1.0 / delta[i];
      double ta = (bounds[i][0] - origin[i]) * invD;
      double tb = (bounds[i][1] - origin[i]) * invD;
      if (ta > tb) {
        std::swap(ta, tb);
      }
      tmin = std::max(tmin, ta);
      tmax = std::min(tmax, tb);
      if (tmin > tmax + 1e-9)
        return {};
    }
  }

  // If corner graze, then tmin == tmax caller should handle.
  return std::make_pair(tmin, tmax);
}

// TODO Can just turn to a single double if new code works
inline static std::vector<PixelIntersection>
pixel_intersections(Point p0, Point p1, const std::vector<PointI> &pixel,
                    double k) {
  if constexpr (false) {
    std::vector<PixelIntersection> result;

    [[maybe_unused]] auto bb =
        Rect::make_from_corners(p0, p1).adjusted(-k, -k, k, k);

    auto it =
        std::lower_bound(pixel.begin(), pixel.end(), bb.left(),
                         [](const PointI &p, double c) { return p.x < c; });

    for (; it != pixel.end(); ++it) {
      if (it->x > bb.right()) {
        break;
      }

      if (it->y < bb.top() || it->y > bb.bottom()) {
        // magnets are NOT y-sorted
        continue;
      }

      auto p = Point{double(it->x), double(it->y)};
      if (epsilon_equals(p0, p) || epsilon_equals(p1, p)) {
        // Skip if pixel is an endpoint
        continue;
      }

      if (const auto parameter =
              priv::intersect_segment_with_pixel(p0, p1, p)) {
        result.push_back({p, parameter->first, parameter->second});
      }
    }

    return result;
  }

  std::vector<PixelIntersection> result;

  [[maybe_unused]] auto bb =
      Rect::make_from_corners(p0, p1).adjusted(-k, -k, k, k);

  for (const auto &pI : pixel) {
    auto p = Point(pI.x, pI.y);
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

[[nodiscard]] inline int
add_sweep_event_pair(const Point &p0, const Point &p1, const PathCookie &cookie,
                     int localCount, double precision,
                     std::vector<StableSnapRound::SweepEvent> &output) {
  if (auto seg = Segment(p0 / precision, p1 / precision); !seg.is_point()) {
    localCount++;
    StableSnapRound::SweepEvent::create_event_pair(seg, {cookie}, localCount,
                                                   output);
  }
  return localCount;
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
          localCount = add_sweep_event_pair(p, pi.mPoint, cookie, localCount,
                                            precision, output);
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
      localCount =
          add_sweep_event_pair(p, p1, cookie, localCount, precision, output);
    } else {
      output.push_back(StableSnapRound::CookiedEdge{Segment{p, p1}, cookie});
    }
  }

  return localCount;
}

int add_segment_candidate2(int localCount, const Segment &urSeg,
                           PathCookie cookie, double precision,
                           SnapRoundPixels::PixelSet &pixelSet,
                           std::vector<StableSnapRound::SweepEvent> &output,
                           int depth = 0) {

  if (depth > FL_REASONABLE_RECURSION_MAX) {
    return localCount;
  }

  Point rP0 = round(urSeg.p0());
  Point rPn = round(urSeg.pn());

  auto bb = urSeg.bounds();

  // we can maybe use bb to optimize

  if (epsilon_equals(urSeg.p0(), urSeg.pn(), precision)) {
    // TOO small to split
    return localCount;
  }

  bb = bb.adjusted(-0.5, -0.5, 0.5, 0.5);
  auto it = std::lower_bound(pixelSet.m_pins.begin(), pixelSet.m_pins.end(),
                             bb.left(),
                             [](const PointI &p, double x) { return p.x < x; });

  std::optional<double> bestT;
  PointI bestPin;

  for (; it != pixelSet.m_pins.end() && it->x <= bb.right(); ++it) {
    if (it->y < bb.top() || it->y > bb.bottom())
      continue;

    Point p{double(it->x), double(it->y)};
    // Ignore endpoints
    if (epsilon_equals(urSeg.p0(), p) || epsilon_equals(urSeg.pn(), p))
      continue;

    if (auto px =
            priv::intersect_segment_with_pixel(urSeg.p0(), urSeg.pn(), p)) {
      auto t = (px->first + px->second) / 2.0;
      // Stability Check: Original vs Rounded
      double a1 = signed_area(urSeg.p0(), urSeg.pn(), p);
      double a2 = signed_area(rP0, rPn, p);

      if (a1 * a2 >= -1e-12) {
        // To keep it stable, split at the first discovered pin
        if (!bestT || t < *bestT) {
          bestT = t;
          bestPin = *it;
        }
      }
    }
  }

  if (bestT) {
    // Recursive Split: Split original segment at the discovered pin
    // This discovered pin should also be promoted to a Magnet for future passes

    // TODO is this possible? If it is, I think times need to be updated?

    auto newVertex = urSeg.valueAt(*bestT);
    auto snappedF = round(newVertex);
    auto snapped = PointI(static_cast<int64_t>(snappedF.x),
                          static_cast<int64_t>(snappedF.y));
    auto it = std::lower_bound(
        pixelSet.m_magnets.begin(), pixelSet.m_magnets.end(), snapped,
        [](const PointI &a, const PointI &b) { return SimpleCompI{}(a, b); });

    if (it == pixelSet.m_magnets.end() || *it != snapped) {
      pixelSet.m_magnets.insert(it, snapped);
    }

    Segment left(urSeg.p0(), snappedF);
    Segment right(snappedF, urSeg.pn());

    auto t1 = *bestT;
    auto t2 = cookie.m_time_range.t1;
    cookie.m_time_range.t1 = t1;
    localCount = add_segment_candidate2(localCount, left, cookie, precision,
                                        pixelSet, output, depth + 1);
    cookie.m_time_range = {t1, t2};
    localCount = add_segment_candidate2(localCount, right, cookie, precision,
                                        pixelSet, output, depth + 1);
  } else {
    // Finalize: No splits needed, add to store with rounded coordinates
    if (!epsilon_equals(rP0, rPn)) {
      localCount =
          add_sweep_event_pair(rP0, rPn, cookie, localCount, precision, output);
    }
  }
  return localCount;
}

static int process_segment(int localCount, const Segment &urSeg,
                           PathCookie cookie, double precision,
                           SnapRoundPixels::PixelSet &pixelSet,
                           std::vector<StableSnapRound::SweepEvent> &events) {

  if constexpr (false) {
    std::vector<double> splitParams = {0.0, 1.0};

    // 1. Optimized Search for existing Magnets
    auto bb = urSeg.bounds().adjusted(-0.5, -0.5, 0.5, 0.5);
    auto it = std::lower_bound(
        pixelSet.m_magnets.begin(), pixelSet.m_magnets.end(), bb.left(),
        [](const PointI &p, double x) { return p.x < x; });

    for (; it != pixelSet.m_magnets.end() && it->x <= bb.right(); ++it) {
      if (it->y < bb.top() || it->y > bb.bottom()) {
        continue;
      }

      Point p{double(it->x), double(it->y)};
      if (auto t =
              priv::intersect_segment_with_pixel(urSeg.p0(), urSeg.pn(), p)) {
        splitParams.push_back((t->first + t->second) / 2.0);
      }
    }

    // 2. Sort and unique split parameters
    std::sort(splitParams.begin(), splitParams.end());
    splitParams.erase(
        std::unique(splitParams.begin(), splitParams.end(),
                    [](double a, double b) { return std::abs(a - b) < 1e-9; }),
        splitParams.end());

    // 3. Process each interval
    for (size_t i = 0; i < splitParams.size() - 1; ++i) {
      auto ct0 = splitParams[i];
      auto ct1 = splitParams[i + 1];
      cookie.m_time_range = {ct0, ct1};
      Segment subSeg(urSeg.valueAt(ct0), urSeg.valueAt(ct1));

      localCount = priv::add_segment_candidate2(localCount, subSeg, cookie,
                                                precision, pixelSet, events);
    }
    return localCount;
  }

  const auto &p0 = round(urSeg.p0());
  const auto &p1 = round(urSeg.pn());

  if (int_equals(p0, p1)) {
    // we don't care about empty pins
    return localCount;
  }

  auto p = p0;
  auto candidateIntersections = priv::pixel_intersections(
      urSeg.p0(), urSeg.pn(), pixelSet.m_magnets, precision);
  priv::sort_by_parameter(candidateIntersections);

  for (const auto &mi : candidateIntersections) {
    cookie.m_time_range.t1 = (mi.mMin + mi.mMax) / 2.0;
    localCount =
        priv::add_segment_candidate(localCount, urSeg, cookie, p, mi.mPoint,
                                    pixelSet.m_pins, precision, events);

    std::swap(cookie.m_time_range.t0, cookie.m_time_range.t1);
    // Advance to next magnet
    p = mi.mPoint;
  }

  cookie.m_time_range.t1 = 1.0;

  // Final segment
  localCount = priv::add_segment_candidate(localCount, urSeg, cookie, p, p1,
                                           pixelSet.m_pins, precision, events);
  return localCount;
}

} // namespace priv

std::vector<Point> StableSnapRound::run_partial(EdgeStore &edgeStore,
                                                double precision,
                                                double flatten_tolerance) {
  auto intersections = priv::create_intersections(flatten_tolerance, edgeStore);

  for (const auto &intersection : intersections) {
    auto pt = round(intersection);
    edgeStore.add_magnet(PointI(int64_t(pt.x), int64_t(pt.y)));
  }

  edgeStore.sort_and_prune_pixels();
  return intersections;
}

std::vector<StableSnapRound::SweepEvent>
StableSnapRound::create_sweep_event_queue(const EdgeStore &edgeStore,
                                          double precision) {

  std::vector<SweepEvent> result;

  int ct = 0;

  auto pixelCopy = edgeStore.pixel_set();

  // If we want to parallelize this, we need to modify the backstore since a
  // segment may get split at any time.

  for (const auto &segSplit : edgeStore.level1_segments()) {
    if (segSplit.mInterval.is_empty()) {
      auto maybeLine = segSplit.mSegment.as_line();
      ct = priv::process_segment(
          ct, maybeLine ? *maybeLine : segSplit.mSegment.segment(),
          segSplit.mCookie, precision, pixelCopy, result);
    } else {
      for (auto i = segSplit.mInterval.start(); i < segSplit.mInterval.end();
           ++i) {
        auto subSeg = edgeStore.get_split_segment_at(i);
        if (!subSeg || !subSeg->mSegment.is_line()) {
          FL_ASSERT(false);
          continue;
        }
        ct = priv::process_segment(ct, *subSeg->mSegment.as_line(),
                                   subSeg->mCookie, precision, pixelCopy,
                                   result);
      }
    }
  }

  for (auto r : result) {
      std::cout << r.event_p0().x << "," << r.event_p0().y << " -> ";
      std::cout << r.event_p1().x << "," << r.event_p1().y << " -- ";
      std::cout << "Left: " << r.m_left << "  -- ";
      std::cout << std::endl;
  }

  std::sort(result.begin(), result.end(), SweepEvent::QueueCompare{});
  return result;
}

} // namespace flbool
