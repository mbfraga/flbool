// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#include "fl_stable_snap_round.h"
#include "fl_intersect_util.h"

#include <algorithm>
#include <set> // Only for the disabled kNewCreateIntersectionsAlgo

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
};

using IndexedSweepEvent = EdgeSweepEvent<IndexedSweepInfo>;

/// Robust Comparator for the Sweep-Line Status Set.
/// Uses orientation tests (signed area) to ensure the set remains valid
/// even when segments are nearly parallel or share endpoints.
struct RobustStatusComparator {
  bool operator()(const IndexedSweepEvent &a,
                  const IndexedSweepEvent &b) const {
    if (a.m_key == b.m_key)
      return false;

    const Segment &segA = a.m_segment;
    const Segment &segB = b.m_segment;

    if (epsilon_equals(segA.p0(), segB.p0())) {
      // Shared left endpoint: order by slope (upper segment = smaller in
      // status)
      double area = signed_area(segA.p0(), segA.pn(), segB.pn());
      if (std::abs(area) > 1e-12)
        return area > 0; // B's end is left/above A's end → A is below → A < B
    } else if (segA.p0().x < segB.p0().x ||
               (segA.p0().x == segB.p0().x && segA.p0().y < segB.p0().y)) {
      // A starts earlier: is B's start above or below A?
      double area = signed_area(segA.p0(), segA.pn(), segB.p0());
      if (std::abs(area) > 1e-12)
        return area > 0; // B.p0 is above A → A < B
    } else {
      // B starts earlier: is A's start above or below B?
      double area = signed_area(segB.p0(), segB.pn(), segA.p0());
      if (std::abs(area) > 1e-12)
        return area < 0; // A.p0 is below B → A < B
    }

    return a.m_key < b.m_key;
  }
};

/// The Bentley-Ottmann version is incomplete, so it misses intersections: it
/// never queues crossings as events, which means that the status order goes
/// stale after a crossing and new neighbours are not tested. It also orders
/// quads by their chord. Do not enable until that is resolved.
static constexpr bool kNewCreateIntersectionsAlgo = false;
static constexpr bool kNewProcessAlgo = true;
static constexpr bool kNewPixelIntersectionAlgo = true;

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

/// Keys are indices of level 1 segments
void check_and_intersect(int a_key, int b_key, double flatten_tolerance, EdgeStore &edgeStore,
                         std::vector<Point> &outputIntersections) {

  // 1. Avoid self-intersection and redundant checks
  if (a_key == b_key) {
    return;
  }

  const auto &a = edgeStore.level1_segments()[size_t(a_key)];
  const auto &b = edgeStore.level1_segments()[size_t(b_key)];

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
  //
  // The quad has to be flattened, and intersected as such: only the flattened
  // sub-segments (or the chord, if never flattened) make it into the sweep
  // events, so a point on the true curve may miss their pixels.
  else if (maybeLineA || maybeLineB) {
    const auto &line = maybeLineA ? *maybeLineA : *maybeLineB;
    const auto quadKey = maybeLineA ? b_key : a_key;

    const auto *quadInfo =
        edgeStore.split_and_cache_quad_at(quadKey, flatten_tolerance);
    if (!quadInfo) {
      return;
    }

    for (auto i = quadInfo->mInterval.start(); i < quadInfo->mInterval.end();
         ++i) {
      const auto *sub = edgeStore.get_split_segment_at(int(i));
      if (auto pt = IntersectUtils::intersection_between_segments(
              *sub->mSegment.as_line(), line)) {
        outputIntersections.push_back(*pt);
      }
    }
  }
  // 4. Case: Quad vs Quad
  // It is theoretically not hard to calculate intersections of quads, but we
  // still need split the edgeStore reference for future referencing
  else {
    // Flatten quads and find intersections
    auto segInfoA = edgeStore.split_and_cache_quad_at(size_t(a_key),
                                                      flatten_tolerance);
    auto segInfoB = edgeStore.split_and_cache_quad_at(size_t(b_key),
                                                      flatten_tolerance);

    if (segInfoA && segInfoB) {
      for (auto i = segInfoA->mInterval.m_start; i < segInfoA->mInterval.m_end;
           ++i) {
        const auto &subA = edgeStore.get_split_segment_at(i);
        for (auto j = segInfoB->mInterval.m_start;
             j < segInfoB->mInterval.m_end; ++j) {
          const auto &subB = edgeStore.get_split_segment_at(j);
          if (auto pt = IntersectUtils::intersection_between_segments(
                  *subA->mSegment.as_line(), *subB->mSegment.as_line())) {
            outputIntersections.push_back(*pt);
          }
        }
      }
    }
  }
}

static std::vector<Point> create_intersections(double flatten_tolerance,
                                               EdgeStore &edgeStore) {
  std::vector<Point> intersections;

  if constexpr (kNewCreateIntersectionsAlgo) {
    // Bentley-Ottman O((N+K) log N)

    // 1. Build initial Event Queue (Left/Right endpoints)
    int ct = 0;
    std::vector<IndexedSweepEvent> events;
    for (const auto &s : edgeStore.level1_segments()) {
      if (const auto &seg = s.mSegment.segment(); !seg.is_point()) {
        IndexedSweepEvent::create_event_pair(seg, ct, ct, events);
      }
      ++ct;
    }

    std::sort(events.begin(), events.end(), SimpleQueueCompare());

    // 2. Sweep-Line Status Set
    std::set<IndexedSweepEvent, RobustStatusComparator> status;
    std::vector<std::set<IndexedSweepEvent, RobustStatusComparator>::iterator>
        iterCache;
    iterCache.resize(edgeStore.level1_segments().size(), status.end());

    std::set<std::pair<int, int>> scheduled;

    auto maybe_check = [&](const IndexedSweepEvent &a,
                           const IndexedSweepEvent &b) {
      auto key = std::minmax(a.m_key, b.m_key);
      if (scheduled.insert(key).second) {
        check_and_intersect(a.m_key, b.m_key, flatten_tolerance, edgeStore,
                            intersections);
      }
    };

    for (const auto &qe : events) {

      if (qe.m_left &&
          epsilon_equals(qe.m_segment.m_p0.x, qe.m_segment.m_p1.x)) {

        double yMin = std::min(qe.m_segment.p0().y, qe.m_segment.pn().y);
        double yMax = std::max(qe.m_segment.p0().y, qe.m_segment.pn().y);

        // Create a dummy event to find the yMin start position in the status
        // set
        IndexedSweepEvent dummy = qe;
        dummy.m_segment = Segment({qe.m_segment.p0().x, yMin},
                                  {qe.m_segment.p0().x + 1.0, yMin});

        auto it = status.lower_bound(dummy);
        while (it != status.end()) {
          // Calculate vertical position of current segment at this X
          double currentY = it->m_segment.y_at_x(qe.m_segment.p0().x);
          if (currentY > (yMax + 1e-11)) {
            break;
          }

          // std::cout << std::format("V0: {}, {}", it->m_key, qe.m_key)
          //           << std::endl;
          maybe_check(qe, *it);
          ++it;
        }
        // Note: We don't insert vertical lines into status; they are
        // instantaneous
        continue;
      }

      if (qe.m_left) {
        // std::cout << std::format("L: {} ({} {} -> {} {})", qe.m_key,
        //                          qe.event_p0().x, qe.event_p0().y,
        //                          qe.event_p1().x, qe.event_p1().y)
        //           << std::endl;
        auto [it, inserted] = status.insert(qe);
        iterCache[qe.m_key] = it;

        // std::cout << "QUEUE: ";
        // for (auto &s : status) {
        //   std::cout << " " << s.m_key;
        // }
        // std::cout << std::endl;

        if (it != status.begin()) {
          // std::cout << std::format("C0: {}, {}", it->m_key,
          //                          std::prev(it)->m_key)
          //           << std::endl;
          maybe_check(*it, *std::prev(it));
        }
        auto next = std::next(it);
        if (next != status.end()) {
          // std::cout << std::format("C1: {}, {}", it->m_key, next->m_key)
          //           << std::endl;
          maybe_check(*it, *next);
        }
      } else {
        // std::cout << std::format("R: {} ({} {} -> {} {})", qe.m_key,
        //                          qe.event_p0().x, qe.event_p0().y,
        //                          qe.event_p1().x, qe.event_p1().y)
        //           << std::endl;
        auto it = iterCache[qe.m_key];
        if (it != status.end()) {
          auto prev = (it == status.begin()) ? status.end() : std::prev(it);
          auto next = std::next(it);
          if (prev != status.end() && next != status.end()) {
            // std::cout << std::format("C2: {}, {}", prev->m_key, next->m_key)
            //           << std::endl;
            maybe_check(*prev, *next);
          }
          status.erase(it);
          iterCache[qe.m_key] = status.end();
        }
      }
      // intersection branch?
    }

    return intersections;
  } else {
    auto queue = create_intersection_queue(edgeStore.level1_segments());

    // Sorted keys of the active segments
    std::vector<int> status;

    // Coordinates are in pixels. The margin makes sure that a quad is flattened
    // if anything may snap to one of its pixels, since otherwise its chord would
    // be the one getting split.
    std::vector<Rect> bounds;
    bounds.reserve(edgeStore.level1_segments().size());
    for (const auto &s : edgeStore.level1_segments()) {
      bounds.push_back(s.mSegment.bounds().adjusted(-0.5, -0.5, 0.5, 0.5));
    }

    // Super inefficient. There should be a smarter way to not go over all
    // actives every single time
    for (const auto &qe : queue) {
      if (qe.m_left) {
        const auto &qeBounds = bounds[size_t(qe.m_key)];
        for (const int key : status) {
          if (qeBounds.intersects(bounds[size_t(key)])) {
            check_and_intersect(qe.m_key, key, flatten_tolerance, edgeStore,
                                intersections);
          }
        }

        // Add to sweepline
        status.insert(std::lower_bound(status.begin(), status.end(), qe.m_key),
                      qe.m_key);
      } else {
        // Remove from sweepline
        if (auto f = std::lower_bound(status.begin(), status.end(), qe.m_key);
            f != status.end() && *f == qe.m_key) {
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
  if constexpr (kNewPixelIntersectionAlgo) {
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

[[nodiscard]] static int add_segment_candidate(
    int localCount, const Segment &urSeg, const PathCookie &cookie,
    const Point &p0, const Point &p1, const std::vector<PointI> &pins,
    double precision, std::vector<StableSnapRound::SweepEvent> &output) {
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
        localCount = add_sweep_event_pair(p, pi.mPoint, cookie, localCount,
                                          precision, output);
      }
      p = pi.mPoint;
    }
  }

  if (!int_equals(p, p1)) {
    localCount =
        add_sweep_event_pair(p, p1, cookie, localCount, precision, output);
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

  auto bb = urSeg.bounds().adjusted(-0.5001, -0.5001, 0.5001, 0.5001);
  auto it = std::lower_bound(pixelSet.m_pins.begin(), pixelSet.m_pins.end(),
                             bb.left(),
                             [](const PointI &p, double x) { return p.x < x; });

  std::optional<double> bestT;

  // for (; it != pixelSet.m_pins.end() && it->x <= bb.right(); ++it) {
  //   if (it->y < bb.top() || it->y > bb.bottom()) {
  //     continue;
  //   }

  //  Point p{double(it->x), double(it->y)};
  //  // Ignore endpoints
  //  if (epsilon_equals(urSeg.p0(), p) || epsilon_equals(urSeg.pn(), p)) {
  //    continue;
  //  }

  //  if (auto px =
  //          priv::intersect_segment_with_pixel(urSeg.p0(), urSeg.pn(), p)) {
  //    // Stability Check: Original vs Rounded
  //    // Ensure point doesn't "flip sides" after rounding
  //    double a1 = signed_area(urSeg.p0(), urSeg.pn(), p);
  //    double a2 = signed_area(rP0, rPn, p);

  //    if (a1 * a2 >= -1e-12) {
  //      auto t = (px->first + px->second) / 2.0;
  //      // To keep it stable, split at the first discovered pin
  //      if (!bestT || t < *bestT) {
  //        bestT = t;
  //      }
  //    }
  //  }
  //}

  if (bestT) {
    // Recursive Split: Split original segment at the discovered pin
    // This discovered pin should also be promoted to a Magnet for future passes

    // TODO is this branch possible? If it is, I think times need to be updated?

    auto splitPt = urSeg.valueAt(*bestT);
    double tMid =
        std::lerp(cookie.m_time_range.t0, cookie.m_time_range.t1, *bestT);
    double tEnd = cookie.m_time_range.t1;

    cookie.m_time_range.t1 = tMid;
    localCount =
        add_segment_candidate2(localCount, {urSeg.p0(), splitPt}, cookie,
                               precision, pixelSet, output, depth + 1);
    cookie.m_time_range = {tMid, tEnd};
    localCount =
        add_segment_candidate2(localCount, {splitPt, urSeg.pn()}, cookie,
                               precision, pixelSet, output, depth + 1);

    // old
    // auto splitPt = urSeg.valueAt(*bestT);
    // auto snappedF = round(splitPt);
    // auto snapped = PointI(static_cast<int64_t>(snappedF.x),
    //                      static_cast<int64_t>(snappedF.y));
    // auto it = std::lower_bound(
    //    pixelSet.m_magnets.begin(), pixelSet.m_magnets.end(), snapped,
    //    [](const PointI &a, const PointI &b) { return SimpleCompI{}(a, b); });

    // if (it == pixelSet.m_magnets.end() || *it != snapped) {
    //   pixelSet.m_magnets.insert(it, snapped);
    // }

    // Segment left(urSeg.p0(), snappedF);
    // Segment right(snappedF, urSeg.pn());

    // auto t1 = *bestT;
    // auto t2 = cookie.m_time_range.t1;
    // cookie.m_time_range.t1 = t1;
    // localCount = add_segment_candidate2(localCount, left, cookie, precision,
    //                                     pixelSet, output, depth + 1);
    // cookie.m_time_range = {t1, t2};
    // localCount = add_segment_candidate2(localCount, right, cookie, precision,
    //                                     pixelSet, output, depth + 1);
  } else {
    // Finalize: No splits needed, add to store with rounded coordinates
    if (!epsilon_equals(rP0, rPn)) {
      localCount++;
      StableSnapRound::SweepEvent::create_event_pair(
          Segment(rP0 / precision, rPn / precision), {cookie}, localCount,
          output);
    }
  }
  return localCount;
}

static int process_segment(int localCount, const Segment &urSeg,
                           PathCookie cookie, double precision,
                           SnapRoundPixels::PixelSet &pixelSet,
                           std::vector<StableSnapRound::SweepEvent> &events) {

  if constexpr (kNewProcessAlgo) {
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

  if constexpr (false) {
    for (const auto &segSplit : edgeStore.level1_segments()) {
      if (segSplit.mInterval.is_empty()) {
        Segment urSeg = segSplit.mSegment.as_line()
                            ? *segSplit.mSegment.as_line()
                            : segSplit.mSegment.segment();
        ct = priv::add_segment_candidate2(ct, urSeg, segSplit.mCookie,
                                          precision, pixelCopy, result, 0);
      } else {
        for (auto i = segSplit.mInterval.start(); i < segSplit.mInterval.end();
             ++i) {
          auto subSeg = edgeStore.get_split_segment_at(i);
          ct = priv::add_segment_candidate2(ct, *subSeg->mSegment.as_line(),
                                            subSeg->mCookie, precision,
                                            pixelCopy, result, 0);
        }
      }
    }
  } else {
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
  }
  // for (auto r : result) {
  //     std::cout << r.event_p0().x << "," << r.event_p0().y << " -> ";
  //     std::cout << r.event_p1().x << "," << r.event_p1().y << " -- ";
  //     std::cout << "Left: " << r.m_left << "  -- ";
  //     std::cout << std::endl;
  // }

  std::sort(result.begin(), result.end(), SweepEvent::QueueCompare{});
  return result;
}

} // namespace flbool
