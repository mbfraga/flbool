// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#include "fl_stable_snap_round.h"
#include "fl_intersect_util.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numeric>
#include <set> // Only for the disabled kNewCreateIntersectionsAlgo
#include <span>
#include <utility>
#include <vector>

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

/// The segments that a level 1 segment is made of: itself if it is a line, or
/// the flattened ones if it is a quad (none if it was not flattened)
static std::span<const SubSegRef> flattened_run(const SubSegRef &seg,
                                                const EdgeStore &edgeStore) {
  if (seg.mSegment.is_line()) {
    return {&seg, 1};
  }
  if (seg.mInterval.is_empty()) {
    return {};
  }
  // Segments of a quad are stored consecutively
  return {edgeStore.get_split_segment_at(int(seg.mInterval.start())),
          size_t(seg.mInterval.end() - seg.mInterval.start())};
}

/// Intersects two chains of connected lines that are monotonic in x and y.
///
/// Any part of such a chain is bounded by its first and last point, so parts
/// that are too far apart can be skipped without looking at their segments.
static void intersect_monotonic_runs(std::span<const SubSegRef> a,
                                     std::span<const SubSegRef> b,
                                     std::vector<Point> &outputIntersections) {
  if (a.empty() || b.empty()) {
    return;
  }

  // The margin allows for endpoints that were moved to a pin. It is also needed
  // because an empty Rect, so that of an axis-aligned line, intersects nothing.
  auto bounds = [](std::span<const SubSegRef> run) {
    static constexpr double kMargin = 1e-6;
    return Rect::make_from_corners(run.front().mSegment.p0(),
                                   run.back().mSegment.pn())
        .adjusted(-kMargin, -kMargin, kMargin, kMargin);
  };
  if (!bounds(a).intersects(bounds(b))) {
    return;
  }

  if (a.size() == 1 && b.size() == 1) {
    if (auto pt = IntersectUtils::intersection_between_segments(
            *a.front().mSegment.as_line(), *b.front().mSegment.as_line())) {
      outputIntersections.push_back(*pt);
    }
    return;
  }

  // Halve the longest one
  if (a.size() < b.size()) {
    std::swap(a, b);
  }
  const auto half = a.size() / 2;
  intersect_monotonic_runs(a.first(half), b, outputIntersections);
  intersect_monotonic_runs(a.subspan(half), b, outputIntersections);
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
  // 3. Case: at least one quad
  //
  // Quads have to be flattened, and intersected as such: only the flattened
  // sub-segments (or the chord, if never flattened) make it into the sweep
  // events, so a point on the true curve may miss their pixels.
  else {
    const auto *infoA =
        edgeStore.split_and_cache_quad_at(a_key, flatten_tolerance);
    const auto *infoB =
        edgeStore.split_and_cache_quad_at(b_key, flatten_tolerance);

    if (infoA && infoB) {
      intersect_monotonic_runs(flattened_run(*infoA, edgeStore),
                               flattened_run(*infoB, edgeStore),
                               outputIntersections);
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
      bounds.push_back(s.mSegment.bounds().adjusted(-kPixelReach, -kPixelReach,
                                                    kPixelReach, kPixelReach));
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
  // Has to match `round`
  const double cx = p.x - kPixelShift.x;
  const double cy = p.y - kPixelShift.y;
  const double bounds[2][2] = {{cx - 0.5, cx + 0.5}, {cy - 0.5, cy + 0.5}};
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

/// Finds the pixels near a segment.
///
/// Pixels are put in columns, and sorted by y in each column. In every column
/// that a segment passes through, it only has to look at the y range that it
/// has there. Looking at its whole bounding box is much slower for long
/// diagonal segments.
class PixelIndex {
public:
  /// `pixels` have to be sorted by x
  explicit PixelIndex(const std::vector<PointI> &pixels) : m_pixels(pixels) {
    if (m_pixels.empty()) {
      return;
    }

    // As many columns as there are pixels in each, on average
    m_left = double(m_pixels.front().x);
    const double range = double(m_pixels.back().x) - m_left + 1.0;
    m_width = std::max(1.0, std::ceil(range / std::sqrt(double(m_pixels.size()))));

    m_starts.assign(column(double(m_pixels.back().x)) + 2, m_pixels.size());
    m_starts[0] = 0;
    size_t col = 0;
    for (size_t i = 0; i < m_pixels.size(); ++i) {
      while (col < column(double(m_pixels[i].x))) {
        m_starts[++col] = i;
      }
    }

    for (size_t c = 0; c + 1 < m_starts.size(); ++c) {
      std::sort(m_pixels.begin() + std::ptrdiff_t(m_starts[c]),
                m_pixels.begin() + std::ptrdiff_t(m_starts[c + 1]),
                [](const PointI &a, const PointI &b) {
                  return a.y != b.y ? a.y < b.y : a.x < b.x;
                });
    }
  }

  /// Calls `visit` for all pixels in `bounds` that `seg` touches, and for some
  /// that it does not, in no particular order
  template <typename Visitor>
  void visit_near(const Segment &seg, const Rect &bounds,
                  Visitor &&visit) const {
    if (m_pixels.empty() || bounds.right() < m_left ||
        bounds.left() > m_left + m_width * double(m_starts.size() - 1)) {
      return;
    }

    const Point p0 = seg.p0();
    const Point d{seg.pn().x - p0.x, seg.pn().y - p0.y};
    // Has to be larger than what `intersect_segment_with_pixel` tolerates,
    // which is relative to the length
    const double reach =
        kPixelReach + 0.01 + 1e-8 * (std::abs(d.x) + std::abs(d.y));

    const size_t last = column(bounds.right());
    for (size_t c = column(bounds.left()); c <= last; ++c) {
      double top = bounds.top();
      double bottom = bounds.bottom();
      if (d.x != 0.0) {
        // Part of the segment that can touch pixels of this column
        const double x0 = m_left + m_width * double(c) - reach;
        const double x1 = x0 + m_width + 2.0 * reach;
        const double y0 =
            p0.y + d.y * std::clamp((x0 - p0.x) / d.x, 0.0, 1.0);
        const double y1 =
            p0.y + d.y * std::clamp((x1 - p0.x) / d.x, 0.0, 1.0);
        top = std::max(top, std::min(y0, y1) - reach);
        bottom = std::min(bottom, std::max(y0, y1) + reach);
      }

      const auto end = m_pixels.begin() + std::ptrdiff_t(m_starts[c + 1]);
      auto it = std::lower_bound(
          m_pixels.begin() + std::ptrdiff_t(m_starts[c]), end, top,
          [](const PointI &p, double y) { return double(p.y) < y; });
      for (; it != end && double(it->y) <= bottom; ++it) {
        if (double(it->x) >= bounds.left() && double(it->x) <= bounds.right()) {
          visit(Point{double(it->x), double(it->y)});
        }
      }
    }
  }

private:
  /// Column that contains `x`, or the closest one
  [[nodiscard]] size_t column(double x) const {
    const double c = std::max(0.0, std::floor((x - m_left) / m_width));
    return m_starts.empty() ? size_t(c)
                            : size_t(std::min(c, double(m_starts.size() - 2)));
  }

  std::vector<PointI> m_pixels;
  std::vector<size_t> m_starts; ///< First pixel per column, and the end
  double m_left = 0;
  double m_width = 1;
};

/// Adds the rounded version of `urSeg`, from `r0` to `r1`.
///
/// Rounding must not move the segment over a pin, so any pin that would change
/// sides becomes a vertex. Always taking the furthest one first leaves the
/// others on the side they were on. Pins on the rounded segment are split at as
/// well, so that segments only touch at endpoints.
int add_segment_candidate2(int localCount, const Segment &urSeg,
                           const Point &r0, const Point &r1, double t0,
                           double t1, PathCookie cookie, double precision,
                           const PixelIndex &pins,
                           std::vector<StableSnapRound::SweepEvent> &output,
                           int depth = 0) {
  if (epsilon_equals(r0, r1)) {
    return localCount;
  }

  if (depth <= FL_REASONABLE_RECURSION_MAX) {
    const auto bb = Rect::make_from_corners(r0, r1).adjusted(-1, -1, 1, 1);

    std::optional<Point> split;
    double splitT = 0;
    double maxArea = -1;

    pins.visit_near(urSeg, bb, [&](const Point &p) {
      if (epsilon_equals(r0, p) || epsilon_equals(r1, p)) {
        return;
      }

      const auto px = intersect_segment_with_pixel(urSeg.p0(), urSeg.pn(), p);
      if (!px) {
        return;
      }

      const double t = (px->first + px->second) / 2.0;
      if (t <= t0 || t >= t1) {
        return;
      }

      const double before = signed_area(urSeg.p0(), urSeg.pn(), p);
      const double after = signed_area(r0, r1, p);
      if (before * after > 0) {
        return;
      }

      // Pins are in no particular order, so ties need a rule
      const double area = std::abs(after);
      if (area > maxArea ||
          (area == maxArea && lexicographically_less(p, *split))) {
        maxArea = area;
        split = p;
        splitT = t;
      }
    });

    if (split) {
      localCount =
          add_segment_candidate2(localCount, urSeg, r0, *split, t0, splitT,
                                 cookie, precision, pins, output, depth + 1);
      return add_segment_candidate2(localCount, urSeg, *split, r1, splitT, t1,
                                    cookie, precision, pins, output, depth + 1);
    }
  }

  cookie.m_time_range = {t0, t1};
  localCount++;
  StableSnapRound::SweepEvent::create_event_pair(
      Segment(r0 / precision, r1 / precision), {cookie}, localCount, output);
  return localCount;
}

static int process_segment(int localCount, const Segment &urSeg,
                           PathCookie cookie, double precision,
                           const SnapRoundPixels::PixelSet &pixelSet,
                           const PixelIndex &magnets, const PixelIndex &pins,
                           std::vector<StableSnapRound::SweepEvent> &events) {

  if constexpr (kNewProcessAlgo) {
    const Point r0 = round(urSeg.p0());
    const Point r1 = round(urSeg.pn());
    std::vector<std::pair<double, Point>> splits;

    // 1. Optimized Search for existing Magnets
    auto bb = urSeg.bounds().adjusted(-kPixelReach, -kPixelReach, kPixelReach,
                                      kPixelReach);
    magnets.visit_near(urSeg, bb, [&](const Point &p) {
      if (auto t =
              priv::intersect_segment_with_pixel(urSeg.p0(), urSeg.pn(), p)) {
        if (!epsilon_equals(p, r0) && !epsilon_equals(p, r1)) {
          splits.push_back({(t->first + t->second) / 2.0, p});
        }
      }
    });

    // 2. Sort along the segment. Magnets are used as they are: the segment may
    // only graze the pixel, and then its own point can round to a neighbour
    std::sort(splits.begin(), splits.end(),
              [](const auto &a, const auto &b) {
                return a.first != b.first
                           ? a.first < b.first
                           : lexicographically_less(a.second, b.second);
              });
    splits.insert(splits.begin(), {0.0, r0});
    splits.push_back({1.0, r1});

    // 3. Process each interval
    for (size_t i = 0; i + 1 < splits.size(); ++i) {
      const auto &[t0, from] = splits[i];
      const auto &[t1, to] = splits[i + 1];
      localCount =
          add_segment_candidate2(localCount, urSeg, from, to, t0, t1, cookie,
                                 precision, pins, events);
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

/// Sorts events by `QueueCompare`.
///
/// Comparing events is slow for large queues, as the outcome is unpredictable.
/// But points are on the snap rounding grid, so they can be packed into integers
/// and radix sorted. What is left to compare are the few events at the same
/// point.
static std::vector<StableSnapRound::SweepEvent>
sorted_queue(std::vector<StableSnapRound::SweepEvent> events,
             double precision) {
  using SweepEvent = StableSnapRound::SweepEvent;

  constexpr size_t kMinRadixSize = 1024; ///< Not worth it for less
  constexpr int kDigitBits = 11;
  constexpr size_t kDigits = size_t(1) << kDigitBits;

  auto gridPoint = [precision](const SweepEvent &ev) {
    const Point p = ev.event_p0();
    return Point(std::round(p.x * precision), std::round(p.y * precision));
  };

  Point min;
  Point max;
  if (!events.empty()) {
    min = max = gridPoint(events.front());
    for (const auto &ev : events) {
      const Point p = gridPoint(ev);
      min = Point(std::min(min.x, p.x), std::min(min.y, p.y));
      max = Point(std::max(max.x, p.x), std::max(max.y, p.y));
    }
  }

  // Both coordinates have to fit in 64 bits
  constexpr double kMaxRange = 4294967295.0;
  const bool fits =
      max.x - min.x <= kMaxRange && max.y - min.y <= kMaxRange;

  if (events.size() < kMinRadixSize || !fits) {
    std::sort(events.begin(), events.end(), SweepEvent::QueueCompare{});
    return events;
  }

  struct Key {
    uint64_t m_point; ///< x in the high bits, y in the low ones
    size_t m_index;
  };

  const int yBits = std::bit_width(uint64_t(max.y - min.y));
  const int bits = yBits + std::bit_width(uint64_t(max.x - min.x));

  std::vector<Key> keys;
  keys.reserve(events.size());
  for (size_t i = 0; i < events.size(); ++i) {
    const Point p = gridPoint(events[i]);
    keys.push_back(
        {(uint64_t(p.x - min.x) << yBits) | uint64_t(p.y - min.y), i});
  }

  // Sort by one digit at a time, starting with the lowest
  std::vector<Key> sorted(keys.size());
  for (int shift = 0; shift < bits; shift += kDigitBits) {
    auto digit = [shift](const Key &key) {
      return size_t(key.m_point >> shift) & (kDigits - 1);
    };

    std::array<size_t, kDigits> offsets{};
    for (const auto &key : keys) {
      ++offsets[digit(key)];
    }
    std::exclusive_scan(offsets.begin(), offsets.end(), offsets.begin(),
                        size_t(0));
    for (const auto &key : keys) {
      sorted[offsets[digit(key)]++] = key;
    }
    std::swap(keys, sorted);
  }

  std::vector<SweepEvent> result;
  result.reserve(events.size());

  for (size_t first = 0; first < keys.size();) {
    size_t last = first;
    for (; last < keys.size() && keys[last].m_point == keys[first].m_point;
         ++last) {
      result.push_back(events[keys[last].m_index]);
    }
    std::sort(result.begin() + std::ptrdiff_t(first), result.end(),
              SweepEvent::QueueCompare{});
    first = last;
  }

  return result;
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

  const auto &pixels = edgeStore.pixel_set();
  const priv::PixelIndex magnets(pixels.m_magnets);
  const priv::PixelIndex pins(pixels.m_pins);

  // If we want to parallelize this, we need to modify the backstore since a
  // segment may get split at any time.

  for (const auto &segSplit : edgeStore.level1_segments()) {
    if (segSplit.mInterval.is_empty()) {
      auto maybeLine = segSplit.mSegment.as_line();
      ct = priv::process_segment(
          ct, maybeLine ? *maybeLine : segSplit.mSegment.segment(),
          segSplit.mCookie, precision, pixels, magnets, pins, result);
    } else {
      for (auto i = segSplit.mInterval.start(); i < segSplit.mInterval.end();
           ++i) {
        auto subSeg = edgeStore.get_split_segment_at(i);
        if (!subSeg || !subSeg->mSegment.is_line()) {
          FL_ASSERT(false);
          continue;
        }
        ct = priv::process_segment(ct, *subSeg->mSegment.as_line(),
                                   subSeg->mCookie, precision, pixels,
                                   magnets, pins, result);
      }
    }
  }

  // for (auto r : result) {
  //     std::cout << r.event_p0().x << "," << r.event_p0().y << " -> ";
  //     std::cout << r.event_p1().x << "," << r.event_p1().y << " -- ";
  //     std::cout << "Left: " << r.m_left << "  -- ";
  //     std::cout << std::endl;
  // }

  return priv::sorted_queue(std::move(result), precision);
}

} // namespace flbool
