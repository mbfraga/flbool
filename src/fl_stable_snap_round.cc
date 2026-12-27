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
#include <limits>
#include <numeric>
#include <optional>
#include <span>
#include <tuple>
#include <utility>
#include <vector>

namespace flbool {

namespace priv {

/// Start or end of a level 1 segment. As small as possible, to sort them fast.
struct IndexedSweepEvent {
  Point m_point;
  int m_key;    ///< Index of the segment
  bool m_left;  ///< Whether this is the left end
};

struct SimpleQueueCompare {
  bool operator()(const IndexedSweepEvent &lhs,
                  const IndexedSweepEvent &rhs) const {
    if (lhs.m_point.x != rhs.m_point.x) {
      return lhs.m_point.x < rhs.m_point.x;
    }

    if (lhs.m_point.y != rhs.m_point.y) {
      return lhs.m_point.y < rhs.m_point.y;
    }

    if (lhs.m_left != rhs.m_left) {
      // Same `y`, sort `!left` before `left` -- this is a bit unintuitive, but
      // you want to make sure you start events before you close others
      return !lhs.m_left;
    }

    return lhs.m_key < rhs.m_key;
  }
};

static std::vector<IndexedSweepEvent> create_intersection_queue(
    const std::vector<SubSegRef> &lvl1_segments) {
  std::vector<IndexedSweepEvent> events;
  events.reserve(2 * lvl1_segments.size());

  int ct = 0;
  for (const auto &s : lvl1_segments) {
    if (const auto &seg = s.mSegment.segment(); !seg.is_point()) {
      const bool isForward = lexicographically_less(seg.p0(), seg.pn());
      events.push_back({seg.p0(), ct, isForward});
      events.push_back({seg.pn(), ct, !isForward});
    }
    ++ct;
  }

  std::sort(events.begin(), events.end(), SimpleQueueCompare{});
  return events;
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
  //
  // It has a part that scales, or it would be lost to rounding far from 0.
  auto bounds = [](std::span<const SubSegRef> run) {
    const Point p0 = run.front().mSegment.p0();
    const Point p1 = run.back().mSegment.pn();
    const double size = std::max(
        {std::abs(p0.x), std::abs(p0.y), std::abs(p1.x), std::abs(p1.y)});
    const double margin = 1e-6 + 1e-15 * size;
    return Rect::make_from_corners(p0, p1).adjusted(-margin, -margin, margin,
                                                    margin);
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
static void check_and_intersect(int a_key,
                                int b_key,
                                double flatten_tolerance,
                                EdgeStore &edgeStore,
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
    // Both first, as flattening one invalidates the lines of the other
    edgeStore.flatten_at(size_t(a_key), flatten_tolerance);
    edgeStore.flatten_at(size_t(b_key), flatten_tolerance);
    intersect_monotonic_runs(edgeStore.lines_at(size_t(a_key)),
                             edgeStore.lines_at(size_t(b_key)),
                             outputIntersections);
  }
}

static std::vector<Point> create_intersections(double flatten_tolerance,
                                               EdgeStore &edgeStore) {
  std::vector<Point> intersections;

  auto queue = create_intersection_queue(edgeStore.level1_segments());

  /// Segment that crosses the sweep line, with its vertical bounds
  struct ActiveSegment {
    double top;
    double bottom;
    int key;
  };
  // In no particular order, so that adding and removing is fast
  std::vector<ActiveSegment> status;
  // Index into `status` by key, -1 if not active
  std::vector<int> statusIndices(edgeStore.level1_segments().size(), -1);

  // Coordinates are in pixels. The bounds have a margin, so that a quad is
  // flattened if anything may snap to one of its pixels, since otherwise its
  // chord would be the one getting split.
  //
  // Still goes over all active segments every single time, which is slow if
  // there are thousands
  for (const auto &qe : queue) {
    if (qe.m_left) {
      const auto bounds =
          edgeStore.level1_segments()[size_t(qe.m_key)].mSegment.bounds();
      const double top = bounds.top() - kPixelReach;
      const double bottom = bounds.bottom() + kPixelReach;
      for (const auto &active : status) {
        // Both cross the sweep line, so they always overlap in x
        if (top < active.bottom && active.top < bottom) {
          check_and_intersect(qe.m_key, active.key, flatten_tolerance,
                              edgeStore, intersections);
        }
      }

      // Add to sweepline
      statusIndices[size_t(qe.m_key)] = int(status.size());
      status.push_back({top, bottom, qe.m_key});
    } else {
      // Remove from sweepline, by moving the last one to its place
      if (const int index = statusIndices[size_t(qe.m_key)]; index >= 0) {
        status[size_t(index)] = status.back();
        statusIndices[size_t(status.back().key)] = index;
        status.pop_back();
        statusIndices[size_t(qe.m_key)] = -1;
      } else {
        // "SnapRound2: Status event not found";
        FL_ASSERT(false,
                  "Failed to find left side of edge. Sometimes this can "
                  "happen if you allow lines that reduce to points");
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
      // No tolerance: times are relative to the length, so for long segments
      // even a tiny one is more than `kPixelShift`. A segment that ends on the
      // border of a pixel would also visit the one next to it.
      if (tmin > tmax) {
        return {};
      }
    }
  }

  // If corner graze, then tmin == tmax caller should handle.
  return std::make_pair(tmin, tmax);
}

/// Finds the pixels near a segment.
///
/// Pixels are put in columns, and sorted by y in each column. In every column
/// that a segment passes through, it only has to look at the y range that it
/// has there. Looking at its whole bounding box is much slower for long
/// diagonal segments.
///
/// Columns are divided into rows, to find the start of a y range fast. Most
/// segments are short, so finding their pixels takes longer than visiting them.
class PixelIndex {
 public:
  struct Pixel {
    Point m_point;
    bool m_isPin = false;  ///< Otherwise it is a magnet
  };

  /// No pixel may be in there twice
  explicit PixelIndex(const SnapRoundPixels::PixelSet &set) {
    const size_t count = set.m_magnets.size() + set.m_pins.size();
    if (count == 0) {
      return;
    }

    auto forEach = [&set](auto &&f) {
      for (const auto &p : set.m_magnets) {
        f(Pixel{{double(p.x), double(p.y)}, false});
      }
      for (const auto &p : set.m_pins) {
        f(Pixel{{double(p.x), double(p.y)}, true});
      }
    };

    constexpr double kInfinity = std::numeric_limits<double>::infinity();
    Point min{kInfinity, kInfinity};
    Point max{-kInfinity, -kInfinity};
    forEach([&](const Pixel &p) {
      min = Point(std::min(min.x, p.m_point.x), std::min(min.y, p.m_point.y));
      max = Point(std::max(max.x, p.m_point.x), std::max(max.y, p.m_point.y));
    });
    m_columns = Bands(min.x, max.x, count);
    m_rows = Bands(min.y, max.y, count);

    // Counting sort by cell, `m_starts` is one ahead until all are placed
    m_starts.assign(m_columns.count() * m_rows.count() + 2, 0);
    forEach([&](const Pixel &p) { ++m_starts[cell(p.m_point) + 2]; });
    std::partial_sum(m_starts.begin(), m_starts.end(), m_starts.begin());
    m_pixels.resize(count);
    forEach(
        [&](const Pixel &p) { m_pixels[m_starts[cell(p.m_point) + 1]++] = p; });
    m_starts.pop_back();

    for (size_t c = 0; c + 1 < m_starts.size(); ++c) {
      if (m_starts[c + 1] - m_starts[c] > 1) {
        std::sort(m_pixels.begin() + std::ptrdiff_t(m_starts[c]),
                  m_pixels.begin() + std::ptrdiff_t(m_starts[c + 1]),
                  [](const Pixel &a, const Pixel &b) {
                    return a.m_point.y < b.m_point.y;
                  });
      }
    }
  }

  /// Calls `visit` for all pixels that `intersect_segment_with_pixel` accepts
  /// for `seg`, and for some that it does not, in no particular order
  template <typename Visitor>
  void visit_near(const Segment &seg, Visitor &&visit) const {
    if (m_pixels.empty()) {
      return;
    }

    // Has to be larger than the rounding errors of
    // `intersect_segment_with_pixel`, which are relative to the length
    const Rect exact = seg.bounds();
    const double reach =
        kPixelReach + 0.01 + 1e-8 * (exact.width() + exact.height());
    const Rect bounds = exact.adjusted(-reach, -reach, reach, reach);

    const size_t first = m_columns.index(bounds.left());
    const size_t last = m_columns.index(bounds.right());
    if (first == last) {
      visit_column(first, bounds, bounds.top(), bounds.bottom(), visit);
      return;
    }

    const Point p0 = seg.p0();
    const Point d{seg.pn().x - p0.x, seg.pn().y - p0.y};
    // Almost vertical ones may touch all of their y range in any column
    const bool isVertical = std::abs(d.x) < 1e-12;
    const double inverseDx = isVertical ? 0.0 : 1.0 / d.x;

    for (size_t c = first; c <= last; ++c) {
      double top = bounds.top();
      double bottom = bounds.bottom();
      if (!isVertical) {
        // Part of the segment that can touch pixels of this column
        const double x0 = m_columns.start(c) - reach;
        const double x1 = x0 + m_columns.size() + 2.0 * reach;
        const double y0 =
            p0.y + d.y * std::clamp((x0 - p0.x) * inverseDx, 0.0, 1.0);
        const double y1 =
            p0.y + d.y * std::clamp((x1 - p0.x) * inverseDx, 0.0, 1.0);
        top = std::max(top, std::min(y0, y1) - reach);
        bottom = std::min(bottom, std::max(y0, y1) + reach);
      }
      visit_column(c, bounds, top, bottom, visit);
    }
  }

 private:
  /// Divides a range into bands of the same size: as many as there would be
  /// pixels in each, if all bands had the same number
  class Bands {
   public:
    Bands() = default;
    Bands(double min, double max, size_t pixelCount)
        : m_min(min),
          m_size(std::max(
              1.0,
              std::ceil((max - min + 1.0) / std::sqrt(double(pixelCount))))),
          m_inverse(1.0 / m_size),
          m_last((max - min) * m_inverse) {}

    [[nodiscard]] size_t count() const { return size_t(m_last) + 1; }
    [[nodiscard]] double size() const { return m_size; }
    [[nodiscard]] double start(size_t i) const {
      return m_min + m_size * double(i);
    }

    /// Band that contains `value`, or the closest one. Never decreases if
    /// `value` increases, which matters more than rounding at the borders.
    [[nodiscard]] size_t index(double value) const {
      return size_t(
          int64_t(std::clamp((value - m_min) * m_inverse, 0.0, m_last)));
    }

   private:
    double m_min = 0;
    double m_size = 1;
    double m_inverse = 1;
    double m_last = 0;
  };

  /// Visits the pixels of a column from `top` to `bottom`
  template <typename Visitor>
  void visit_column(size_t column,
                    const Rect &bounds,
                    double top,
                    double bottom,
                    Visitor &&visit) const {
    if (top > bottom) {
      return;
    }
    const size_t cells = column * m_rows.count();
    const size_t first = cells + m_rows.index(top);
    const size_t last = cells + m_rows.index(bottom);

    // All pixels of the rows after the first are below `top`
    const auto begin = m_pixels.begin();
    const auto end = begin + std::ptrdiff_t(m_starts[last + 1]);
    auto it = std::lower_bound(
        begin + std::ptrdiff_t(m_starts[first]),
        begin + std::ptrdiff_t(m_starts[first + 1]), top,
        [](const Pixel &p, double y) { return p.m_point.y < y; });
    for (; it != end && it->m_point.y <= bottom; ++it) {
      if (it->m_point.x >= bounds.left() && it->m_point.x <= bounds.right()) {
        visit(*it);
      }
    }
  }

  /// Cells of the same column are next to each other
  [[nodiscard]] size_t cell(const Point &p) const {
    return m_columns.index(p.x) * m_rows.count() + m_rows.index(p.y);
  }

  std::vector<Pixel> m_pixels;   ///< Sorted by cell, then by y
  std::vector<size_t> m_starts;  ///< First pixel per cell, and the end
  Bands m_columns;
  Bands m_rows;
};

/// Time and pixel at which a segment is split
using Split = std::pair<double, Point>;

/// How far a pin can be from a segment that goes through it, in pixels. Has to
/// allow for endpoints with fewer digits than a double, not just for rounding
/// errors.
static constexpr double kMaxPinDistance = 1e-3;

/// Vectors that are reused for every segment, to not allocate them again
struct SplitBuffers {
  /// Part of a segment that may still have to be split at pins
  struct Part {
    Point m_from;
    Point m_to;
    double m_t0;
    double m_t1;
    size_t m_first_pin;
    size_t m_end_pin;
  };

  std::vector<Split> m_splits;
  std::vector<Split> m_pins;
  std::vector<Part> m_parts;
};

/// Adds the rounded version of `urSeg`, from `r0` to `r1`.
///
/// Rounding must not move the segment over a pin, so any pin that would change
/// sides becomes a vertex. Always taking the furthest one first leaves the
/// others on the side they were on. Pins on the rounded segment are split at as
/// well, so that segments only touch at endpoints.
///
/// So are pins on `urSeg` itself. Another segment that ends there may overlap
/// this one, and rounding would leave a gap between them.
///
/// None of them may be left out, however many there are: otherwise the segment
/// overlaps others that are split there, and the result has open figures. A
/// long line along a flattened curve can have hundreds.
///
/// The pins in `buffers` are those that `urSeg` touches, sorted by time.
static void add_segment_candidate(
    const Segment &urSeg,
    const Point &r0,
    const Point &r1,
    double t0,
    double t1,
    const PathCookie &curve,
    double precision,
    SplitBuffers &buffers,
    std::vector<StableSnapRound::CookiedEdge> &output) {
  auto addEdge = [&](const Point &from, const Point &to, double start,
                     double end) {
    if (epsilon_equals(from, to)) {
      return;
    }
    const auto &range = curve.m_time_range;
    PathCookie cookie = curve;
    cookie.m_time_range = {std::lerp(range.t0, range.t1, start),
                           std::lerp(range.t0, range.t1, end)};
    // Pixels far from the origin can be the same point after scaling back
    if (const Segment seg(from / precision, to / precision);
        !equals(seg.p0(), seg.pn())) {
      output.push_back({seg, cookie});
    }
  };

  const auto &pins = buffers.m_pins;
  if (pins.empty()) {
    addEdge(r0, r1, t0, t1);
    return;
  }

  // Areas are distances times the length
  const double maxAreaSqOn = kMaxPinDistance * kMaxPinDistance *
                             length_squared(urSeg.pn() - urSeg.p0());

  // The next part along the segment is the last one. Every split uses up a pin,
  // so this ends.
  auto &parts = buffers.m_parts;
  parts.assign(1, {r0, r1, t0, t1, 0, pins.size()});
  while (!parts.empty()) {
    const auto part = parts.back();
    parts.pop_back();
    if (epsilon_equals(part.m_from, part.m_to)) {
      continue;
    }
    const auto bb =
        Rect::make_from_corners(part.m_from, part.m_to).adjusted(-1, -1, 1, 1);

    /// Twice the area between the part and a pin. Null if it is not split there
    auto areaTo = [&](const Split &pin) -> std::optional<double> {
      const auto &[t, p] = pin;
      if (t <= part.m_t0 || t >= part.m_t1 || !bb.contains(p) ||
          epsilon_equals(part.m_from, p) || epsilon_equals(part.m_to, p)) {
        return {};
      }
      const double before = signed_area(urSeg.p0(), urSeg.pn(), p);
      const double after = signed_area(part.m_from, part.m_to, p);
      if (before * before > maxAreaSqOn && before * after > 0) {
        return {};
      }
      return std::abs(after);
    };

    size_t split = part.m_end_pin;
    double maxArea = -1;
    for (size_t i = part.m_first_pin; i < part.m_end_pin; ++i) {
      const auto area = areaTo(pins[i]);
      // Ties need a rule that is the same for both directions of a segment
      if (area &&
          (*area > maxArea ||
           (*area == maxArea &&
            lexicographically_less(pins[i].second, pins[split].second)))) {
        maxArea = *area;
        split = i;
      }
    }

    if (split == part.m_end_pin) {
      addEdge(part.m_from, part.m_to, part.m_t0, part.m_t1);
      continue;
    }

    if (maxArea == 0) {
      // All of them are on the rounded part, so it is split at each. Doing that
      // one at a time would be quadratic.
      Point from = part.m_from;
      double t = part.m_t0;
      for (size_t i = part.m_first_pin; i < part.m_end_pin; ++i) {
        if (pins[i].first > t && areaTo(pins[i])) {
          addEdge(from, pins[i].second, t, pins[i].first);
          std::tie(t, from) = pins[i];
        }
      }
      addEdge(from, part.m_to, t, part.m_t1);
      continue;
    }

    const auto &[t, p] = pins[split];
    parts.push_back({p, part.m_to, t, part.m_t1, split + 1, part.m_end_pin});
    parts.push_back({part.m_from, p, part.m_t0, t, part.m_first_pin, split});
  }
}

/// Rounds `urSeg`, and splits it at the magnets and pins it has to go through.
///
/// `buffers` is only an argument to reuse its memory for the next segment.
static void process_segment(const Segment &urSeg,
                            PathCookie cookie,
                            double precision,
                            const PixelIndex &pixels,
                            SplitBuffers &buffers,
                            std::vector<StableSnapRound::CookiedEdge> &output) {
  auto &[splits, pins, parts] = buffers;
  const Point r0 = round(urSeg.p0());
  const Point r1 = round(urSeg.pn());
  splits.clear();
  pins.clear();

  // 1. Find magnets and pins. The intersection has rounding errors that are
  // relative to the length, so magnets also have to be within reach
  const auto bb = urSeg.bounds().adjusted(-kPixelReach, -kPixelReach,
                                          kPixelReach, kPixelReach);
  pixels.visit_near(urSeg, [&](const PixelIndex::Pixel &pixel) {
    const Point &p = pixel.m_point;
    // Endpoints first, as most segments only have their own near them
    if (!pixel.m_isPin &&
        (epsilon_equals(p, r0) || epsilon_equals(p, r1) || !bb.contains(p))) {
      return;
    }
    if (const auto t =
            intersect_segment_with_pixel(urSeg.p0(), urSeg.pn(), p)) {
      (pixel.m_isPin ? pins : splits)
          .push_back({(t->first + t->second) / 2.0, p});
    }
  });

  // 2. Sort along the segment. Magnets are used as they are: the segment may
  // only graze the pixel, and then its own point can round to a neighbour
  auto isEarlier = [](const Split &a, const Split &b) {
    return a.first != b.first ? a.first < b.first
                              : lexicographically_less(a.second, b.second);
  };
  std::sort(splits.begin(), splits.end(), isEarlier);
  std::sort(pins.begin(), pins.end(), isEarlier);
  splits.insert(splits.begin(), {0.0, r0});
  splits.push_back({1.0, r1});

  // 3. Process each interval
  for (size_t i = 0; i + 1 < splits.size(); ++i) {
    const auto &[t0, from] = splits[i];
    const auto &[t1, to] = splits[i + 1];
    add_segment_candidate(urSeg, from, to, t0, t1, cookie, precision, buffers,
                          output);
  }
}

/// Creates both events of every edge, sorted by `QueueCompare`.
///
/// Comparing events is slow for large queues, as the outcome is unpredictable.
/// But points are on the snap rounding grid, so they can be packed into
/// integers and radix sorted. What is left to compare are the few events at the
/// same point.
///
/// Events are large and there are two per edge, so they are only created once
/// their order is known.
static std::vector<StableSnapRound::SweepEvent> sorted_queue(
    const std::vector<StableSnapRound::CookiedEdge> &edges,
    double precision) {
  using SweepEvent = StableSnapRound::SweepEvent;

  constexpr size_t kMinRadixSize = 1024;  ///< Not worth it for less
  constexpr int kDigitBits = 11;
  constexpr size_t kDigits = size_t(1) << kDigitBits;

  // Event i belongs to edge i / 2, and starts at its end if i is odd
  const size_t eventCount = 2 * edges.size();
  auto createEvent = [&edges](size_t i) {
    const auto &edge = edges[i / 2];
    return SweepEvent::create_event(edge.m_segment, edge.m_cookie,
                                    int(i / 2) + 1, i % 2 != 0);
  };

  auto toGrid = [precision](const Point &p) {
    return Point(std::round(p.x * precision), std::round(p.y * precision));
  };

  std::vector<SweepEvent> result;
  result.reserve(eventCount);

  Point min;
  Point max;
  if (!edges.empty()) {
    min = max = toGrid(edges.front().m_segment.p0());
    for (const auto &edge : edges) {
      for (const Point &end : {edge.m_segment.p0(), edge.m_segment.pn()}) {
        const Point p = toGrid(end);
        min = Point(std::min(min.x, p.x), std::min(min.y, p.y));
        max = Point(std::max(max.x, p.x), std::max(max.y, p.y));
      }
    }
  }

  // Both coordinates have to fit in 64 bits
  constexpr double kMaxRange = 4294967295.0;
  const bool fits = max.x - min.x <= kMaxRange && max.y - min.y <= kMaxRange;

  if (eventCount < kMinRadixSize || !fits) {
    for (size_t i = 0; i < eventCount; ++i) {
      result.push_back(createEvent(i));
    }
    std::sort(result.begin(), result.end(), SweepEvent::QueueCompare{});
    return result;
  }

  struct Key {
    uint64_t m_point;  ///< x in the high bits, y in the low ones
    size_t m_event;
  };

  const int yBits = std::bit_width(uint64_t(max.y - min.y));
  const int bits = yBits + std::bit_width(uint64_t(max.x - min.x));

  std::vector<Key> keys;
  keys.reserve(eventCount);
  for (size_t i = 0; i < eventCount; ++i) {
    const auto &segment = edges[i / 2].m_segment;
    const Point p = toGrid(i % 2 != 0 ? segment.pn() : segment.p0());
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
  sorted = {};

  for (size_t first = 0; first < keys.size();) {
    size_t last = first;
    for (; last < keys.size() && keys[last].m_point == keys[first].m_point;
         ++last) {
      result.push_back(createEvent(keys[last].m_event));
    }
    std::sort(result.begin() + std::ptrdiff_t(first), result.end(),
              SweepEvent::QueueCompare{});
    first = last;
  }

  return result;
}

}  // namespace priv

void StableSnapRound::run_partial(EdgeStore &edgeStore,
                                  double flatten_tolerance) {
  auto intersections = priv::create_intersections(flatten_tolerance, edgeStore);

  for (const auto &intersection : intersections) {
    auto pt = round(intersection);
    edgeStore.add_magnet(PointI(int64_t(pt.x), int64_t(pt.y)));
  }

  edgeStore.sort_and_prune_pixels();
}

std::vector<StableSnapRound::SweepEvent>
StableSnapRound::create_sweep_event_queue(const EdgeStore &edgeStore,
                                          double precision) {
  std::vector<CookiedEdge> edges;

  const auto &pixels = edgeStore.pixel_set();
  const priv::PixelIndex index(pixels);

  // Usually two edges cross at a magnet, which splits both
  edges.reserve(edgeStore.level1_segments().size() +
                2 * pixels.m_magnets.size());

  // If we want to parallelize this, we need to modify the backstore since a
  // segment may get split at any time.

  priv::SplitBuffers buffers;
  const auto &segments = edgeStore.level1_segments();
  for (size_t i = 0; i < segments.size(); ++i) {
    const auto lines = edgeStore.lines_at(i);
    if (lines.empty()) {
      // Nothing is close to this quad, so its chord is enough
      priv::process_segment(segments[i].mSegment.segment(), segments[i].mCookie,
                            precision, index, buffers, edges);
    }
    for (const auto &line : lines) {
      priv::process_segment(line.mSegment.segment(), line.mCookie, precision,
                            index, buffers, edges);
    }
  }

  return priv::sorted_queue(edges, precision);
}

}  // namespace flbool
