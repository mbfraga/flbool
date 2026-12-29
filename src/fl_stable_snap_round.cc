// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#include "fl_stable_snap_round.h"
#include "fl_intersect_util.h"
#include "fl_path_graph_slivers.h"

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

/// How far apart two pieces have to be to replace them by straight lines, in
/// pixels per axis. Otherwise a pixel of one could touch the line of the other,
/// which would then be split somewhere else than the curve.
static constexpr double kMinGap = 2.0 * kPixelReach;

/// The same between different paths. Slivers between them are found by
/// comparing the points of both sides, so close ones need all of them. A bit
/// larger than the widest sliver, and than how far stitching goes.
static constexpr double kMinGapBetweenPaths = kMaxSliverWidthPixels + kMinGap;

/// Bounds of a piece, without the detour over width and height
struct PieceBounds {
  explicit PieceBounds(const Piece &piece)
      : m_min(std::min(piece.m_p0.x, piece.m_pn.x),
              std::min(piece.m_p0.y, piece.m_pn.y)),
        m_max(std::max(piece.m_p0.x, piece.m_pn.x),
              std::max(piece.m_p0.y, piece.m_pn.y)) {}

  [[nodiscard]] bool is_within(const PieceBounds &other, double gap) const {
    return m_min.x - other.m_max.x <= gap && other.m_min.x - m_max.x <= gap &&
           m_min.y - other.m_max.y <= gap && other.m_min.y - m_max.y <= gap;
  }
  [[nodiscard]] bool is_within(Point pt, double gap) const {
    return m_min.x - pt.x <= gap && pt.x - m_max.x <= gap &&
           m_min.y - pt.y <= gap && pt.y - m_max.y <= gap;
  }
  /// Whether the line that `line` is on passes by, and stays further away than
  /// `gap`. Long diagonal lines have large bounds, but are not close to most of
  /// what is inside of them.
  [[nodiscard]] bool is_beside(const Piece &line, double gap) const {
    const auto d = line.m_pn - line.m_p0;
    const Point center = (m_min + m_max) * 0.5;
    const Point half = (m_max - m_min) * 0.5 + gap;
    return std::abs(cross_product(d, center - line.m_p0)) >
           std::abs(d.x) * half.y + std::abs(d.y) * half.x;
  }
  [[nodiscard]] double size() const {
    return std::max(m_max.x - m_min.x, m_max.y - m_min.y);
  }

  Point m_min;
  Point m_max;
};

/// Line that replaces several connected ones, along with the area in between.
/// They all go in the same direction, so the ends are also the bounds.
class JoinedLine {
 public:
  explicit JoinedLine(std::span<const Point> points)
      : m_p0(points.front()),
        m_pn(points.back()),
        m_min(std::min(m_p0.x, m_pn.x), std::min(m_p0.y, m_pn.y)),
        m_max(std::max(m_p0.x, m_pn.x), std::max(m_p0.y, m_pn.y)),
        m_normal(m_p0.y - m_pn.y, m_pn.x - m_p0.x) {
    for (const auto &pt : points.subspan(1, points.size() - 2)) {
      const double d = dot_product(m_normal, pt - m_p0);
      m_low = std::min(m_low, d);
      m_high = std::max(m_high, d);
    }
  }

  /// Whether the bounds are within `gap` of those from `q0` to `qn`
  [[nodiscard]] bool is_near_bounds(Point q0, Point qn, double gap) const {
    return std::min(q0.x, qn.x) - m_max.x <= gap &&
           m_min.x - std::max(q0.x, qn.x) <= gap &&
           std::min(q0.y, qn.y) - m_max.y <= gap &&
           m_min.y - std::max(q0.y, qn.y) <= gap;
  }

  /// Range of the parts of a chain that can be within `gap`, by index. The
  /// chain goes in `direction`, and so do all of its parts.
  [[nodiscard]] std::pair<size_t, size_t> find_near(std::span<const Part> parts,
                                                    Point direction,
                                                    double gap) const {
    // Along the axis where fewer are likely to be near
    const bool isX = std::abs(m_normal.y) >= std::abs(m_normal.x);
    const auto axis = isX ? &Point::x : &Point::y;
    const double sign = direction.*axis >= 0 ? 1.0 : -1.0;
    const double from = (sign > 0 ? m_min.*axis : -(m_max.*axis)) - gap;
    const double to = (sign > 0 ? m_max.*axis : -(m_min.*axis)) + gap;
    const auto begin = std::partition_point(
        parts.begin(), parts.end(),
        [&](const Part &part) { return sign * (part.m_pn.*axis) < from; });
    const auto end = std::partition_point(
        begin, parts.end(),
        [&](const Part &part) { return sign * (part.m_p0.*axis) <= to; });
    return {size_t(begin - parts.begin()), size_t(end - parts.begin())};
  }

  /// Whether the area is further than `gap` from a line, as in
  /// `PieceBounds::is_within`. Can miss that at the corners.
  [[nodiscard]] bool is_apart(Point q0, Point qn, double gap) const {
    if (!is_near_bounds(q0, qn, gap)) {
      return true;
    }

    const double d0 = dot_product(m_normal, q0 - m_p0);
    const double dn = dot_product(m_normal, qn - m_p0);
    const double reach = gap * manhattan_length(m_normal);
    if (std::min(d0, dn) - m_high > reach || m_low - std::max(d0, dn) > reach) {
      return true;
    }

    // The same with the normal of the other line
    const Point normal(q0.y - qn.y, qn.x - q0.x);
    const double lengthSq = length_squared(m_normal);
    if (lengthSq == 0.0) {
      return false;
    }
    const double e0 = dot_product(normal, m_p0 - q0);
    const double en = dot_product(normal, m_pn - q0);
    const double scale = dot_product(normal, m_normal) / lengthSq;
    const auto [low, high] = std::minmax({m_low * scale, m_high * scale});
    const double otherReach = gap * manhattan_length(normal);
    return std::min(e0, en) + low > otherReach ||
           std::max(e0, en) + high < -otherReach;
  }

 private:
  static double manhattan_length(Point pt) {
    return std::abs(pt.x) + std::abs(pt.y);
  }

  Point m_p0;
  Point m_pn;
  Point m_min;
  Point m_max;

  // Distances to the line, times its length
  Point m_normal;
  double m_low = 0.0;
  double m_high = 0.0;
};

/// Finds where chains cross, and splits them where they are close to each other
class Intersector {
 public:
  Intersector(EdgeStore &edgeStore, double flattenTolerance)
      : m_store(edgeStore), m_flatten_tolerance(flattenTolerance) {}

  void run();

 private:
  /// Where two chains of a path meet, and leave in opposite directions
  struct Junction {
    int m_a;
    int m_b;
    Point m_point;
  };

  [[nodiscard]] const Piece &piece(int index) const {
    return m_store.pieces()[size_t(index)];
  }

  /// The point that both chains start or end at, if they are in different
  /// quadrants around it. So they can not meet anywhere else.
  [[nodiscard]] static std::optional<Point> find_junction(const Piece &a,
                                                          const Piece &b);

  /// Finds all crossings of two chains
  void find_crossings(int a, int b);

  /// Finds all crossings of two pieces that are within `gap` of each other.
  /// Splits them until every part is either a single line, or further away than
  /// that from all parts of the other one.
  void intersect(int a,
                 const PieceBounds &boundsA,
                 int b,
                 const PieceBounds &boundsB,
                 double gap);
  void intersect_lines(int a, int b);

  /// Splits both chains where a point of one is close to a line of the other.
  /// Returns whether it did.
  bool separate(const Junction &junction);

  /// Splits all parts of a piece that are close to `pt`
  bool split_near(int index, Point pt);

  /// Chain that is close to another one
  struct Neighbor {
    int m_chain;  ///< The one that this is a neighbor of
    int m_other;
    double m_gap;    ///< How far to stay away from it
    int m_junction;  ///< Index of the junction between them, or -1
  };

  /// Halving leaves a trail of ever smaller pieces towards everything that is
  /// close. Joins those that a single line can replace: nothing else may be
  /// between it and the lines that it replaces, or within the gap around that.
  void join_parts();
  void join_parts_of(int chain, std::span<const Neighbor> neighbors);

  EdgeStore &m_store;
  double m_flatten_tolerance;
  std::vector<Neighbor> m_neighbors;
  std::vector<Junction> m_junctions;
  std::vector<Point> m_points;  ///< Only reused to not allocate it again
  std::vector<Point> m_crossings;
};

std::optional<Point> Intersector::find_junction(const Piece &a,
                                                const Piece &b) {
  auto areOpposite = [](Point center, Point p, Point q) {
    const auto dp = p - center;
    const auto dq = q - center;
    return (dp.x < 0 && dq.x > 0) || (dp.x > 0 && dq.x < 0) ||
           (dp.y < 0 && dq.y > 0) || (dp.y > 0 && dq.y < 0);
  };
  for (const auto &[p, farP] :
       {std::pair(a.m_p0, a.m_pn), std::pair(a.m_pn, a.m_p0)}) {
    for (const auto &[q, farQ] :
         {std::pair(b.m_p0, b.m_pn), std::pair(b.m_pn, b.m_p0)}) {
      if (equals(p, q) && areOpposite(p, farP, farQ)) {
        return p;
      }
    }
  }
  return {};
}

void Intersector::find_crossings(int a, int b) {
  const auto &chainA = piece(a);
  const auto &chainB = piece(b);
  if (m_store.is_line(chainA) && m_store.is_line(chainB)) {
    intersect_lines(a, b);
    return;
  }

  // Twins make them part of both paths
  const bool isSamePath = m_store.paths_of(a) == m_store.paths_of(b);
  const double gap = isSamePath ? kMinGap : kMinGapBetweenPaths;
  const PieceBounds boundsA(chainA);
  const PieceBounds boundsB(chainB);
  if (!boundsA.is_within(boundsB, gap) ||
      (m_store.is_line(chainA) && boundsB.is_beside(chainA, gap)) ||
      (m_store.is_line(chainB) && boundsA.is_beside(chainB, gap))) {
    return;
  }
  if (isSamePath) {
    if (const auto point = find_junction(chainA, chainB)) {
      const int junction = int(m_junctions.size());
      m_junctions.push_back({a, b, *point});
      m_neighbors.push_back({a, b, gap, junction});
      m_neighbors.push_back({b, a, gap, junction});
      return;
    }
  }
  m_neighbors.push_back({a, b, gap, -1});
  m_neighbors.push_back({b, a, gap, -1});
  intersect(a, boundsA, b, boundsB, gap);
}

void Intersector::intersect(int a,
                            const PieceBounds &boundsA,
                            int b,
                            const PieceBounds &boundsB,
                            double gap) {
  // Halve the longest one, if it is not a single line
  const bool isALonger = boundsA.size() >= boundsB.size();
  const int longest = isALonger ? a : b;
  const bool canSplitLongest =
      m_store.split_piece(longest, m_flatten_tolerance);
  if (!canSplitLongest &&
      !m_store.split_piece(isALonger ? b : a, m_flatten_tolerance)) {
    if (boundsA.is_within(boundsB, 0.0)) {
      intersect_lines(a, b);
    }
    return;
  }

  const bool isASplit = canSplitLongest == isALonger;
  const int halves = piece(isASplit ? a : b).m_halves;
  const int other = isASplit ? b : a;
  const auto &otherBounds = isASplit ? boundsB : boundsA;
  const bool isOtherLine = m_store.is_line(piece(other));
  for (const int half : {halves, halves + 1}) {
    const PieceBounds bounds(piece(half));
    if (bounds.is_within(otherBounds, gap) &&
        !(isOtherLine && bounds.is_beside(piece(other), gap))) {
      intersect(half, bounds, other, otherBounds, gap);
    }
  }
}

void Intersector::intersect_lines(int a, int b) {
  const auto &lineA = piece(a);
  const auto &lineB = piece(b);
  if (const auto pt = IntersectUtils::intersection_between_segments(
          {lineA.m_p0, lineA.m_pn}, {lineB.m_p0, lineB.m_pn})) {
    m_crossings.push_back(*pt);
  }
}

bool Intersector::split_near(int index, Point pt) {
  if (!PieceBounds(piece(index)).is_within(pt, kMinGap)) {
    return false;
  }
  const bool isNew = piece(index).m_halves < 0;
  if (!m_store.split_piece(index, m_flatten_tolerance)) {
    return false;
  }
  const int halves = piece(index).m_halves;
  const bool isFirstSplit = split_near(halves, pt);
  const bool isSecondSplit = split_near(halves + 1, pt);
  return isNew || isFirstSplit || isSecondSplit;
}

bool Intersector::separate(const Junction &junction) {
  const auto pixel = round(junction.m_point);
  bool isSplit = false;
  for (const auto &[from, to] : {std::pair(junction.m_a, junction.m_b),
                                 std::pair(junction.m_b, junction.m_a)}) {
    const PieceBounds bounds(piece(to));
    m_points.clear();
    m_store.visit_pieces(from, [&](const Piece &part, int) {
      for (const auto &pt : {part.m_p0, part.m_pn}) {
        // Both chains have a vertex in the pixel of the junction
        if (bounds.is_within(pt, kMinGap) && !equals(round(pt), pixel)) {
          m_points.push_back(pt);
        }
      }
    });
    for (const auto &pt : m_points) {
      isSplit |= split_near(to, pt);
    }
  }
  return isSplit;
}

void Intersector::join_parts_of(int chain,
                                std::span<const Neighbor> neighbors) {
  const auto parts = m_store.parts_of(chain);
  m_points.assign(1, parts.front().m_p0);
  for (const auto &part : parts) {
    m_points.push_back(part.m_pn);
  }

  auto isApart = [&](const JoinedLine &line, const Neighbor &neighbor,
                     const Part &other) {
    if (neighbor.m_junction < 0) {
      return line.is_apart(other.m_p0, other.m_pn, neighbor.m_gap);
    }
    // They can not cross, but no point may be close to the line. Both have one
    // in the pixel of the junction.
    const auto pixel = round(m_junctions[size_t(neighbor.m_junction)].m_point);
    return (equals(round(other.m_p0), pixel) ||
            line.is_apart(other.m_p0, other.m_p0, neighbor.m_gap)) &&
           (equals(round(other.m_pn), pixel) ||
            line.is_apart(other.m_pn, other.m_pn, neighbor.m_gap));
  };

  // What was in the way is most likely also in the way of the next one
  size_t lastNeighbor = 0;
  size_t lastPart = 0;
  auto canJoin = [&](const JoinedLine &line) {
    const auto lastParts = m_store.parts_of(neighbors[lastNeighbor].m_other);
    if (!isApart(line, neighbors[lastNeighbor], lastParts[lastPart])) {
      return false;
    }
    for (size_t i = 0; i < neighbors.size(); ++i) {
      const auto &neighbor = neighbors[i];
      const auto &whole = piece(neighbor.m_other);
      if (!line.is_near_bounds(whole.m_p0, whole.m_pn, neighbor.m_gap)) {
        continue;
      }
      const auto others = m_store.parts_of(neighbor.m_other);
      const auto [begin, end] =
          line.find_near(others, whole.m_pn - whole.m_p0, neighbor.m_gap);
      for (size_t k = begin; k < end; ++k) {
        if (!isApart(line, neighbor, others[k])) {
          lastNeighbor = i;
          lastPart = k;
          return false;
        }
      }
    }
    return true;
  };

  // Single lines are already close to something. If that goes on for long, as
  // with outlines that are almost equal, joining them always fails. So skip
  // more of them after every failure.
  constexpr size_t kMaxSkipped = 8;
  auto isSingleLine = [&](const Part &part) {
    return part.m_first_piece == part.m_last_piece &&
           m_store.is_line(piece(part.m_first_piece));
  };
  size_t failures = 0;
  size_t skip = 0;

  // Every try goes over all points again, so do not join too many
  constexpr size_t kMaxJoined = 64;
  size_t count = 0;
  for (size_t first = 0, last = 0; first < parts.size(); first = last + 1) {
    last = first;
    const bool areSingle = first + 1 < parts.size() &&
                           isSingleLine(parts[first]) &&
                           isSingleLine(parts[first + 1]);
    if (areSingle && skip > 0) {
      --skip;
    } else {
      while (last + 1 < parts.size() && last - first + 1 < kMaxJoined &&
             canJoin(JoinedLine(
                 std::span(m_points).subspan(first, last - first + 3)))) {
        ++last;
      }
      failures = areSingle && last == first ? failures + 1 : 0;
      skip = std::min(failures, kMaxSkipped);
    }
    // Neighbors have to see this from now on
    parts[count++] = {m_points[first], m_points[last + 1],
                      parts[first].m_first_piece, parts[last].m_last_piece};
  }
  m_store.truncate_parts(chain, count);
}

void Intersector::join_parts() {
  std::erase_if(m_neighbors, [this](const Neighbor &neighbor) {
    return m_store.parts_of(neighbor.m_chain).size() < 2;
  });
  std::sort(m_neighbors.begin(), m_neighbors.end(),
            [](const Neighbor &a, const Neighbor &b) {
              return a.m_chain != b.m_chain ? a.m_chain < b.m_chain
                                            : a.m_other < b.m_other;
            });
  for (size_t first = 0, end = 0; first < m_neighbors.size(); first = end) {
    const int chain = m_neighbors[first].m_chain;
    while (end < m_neighbors.size() && m_neighbors[end].m_chain == chain) {
      ++end;
    }
    join_parts_of(chain, std::span(m_neighbors).subspan(first, end - first));
  }
}

void Intersector::run() {
  const int chainCount = int(m_store.chain_count());

  // The sweep line passes from left to right. Chains stay active for a bit
  // longer, to also find those that are only close.
  struct Event {
    double x;
    int key;
    bool isLeft;
  };
  std::vector<Event> queue;
  queue.reserve(2 * size_t(chainCount));
  for (int i = 0; i < chainCount; ++i) {
    const PieceBounds bounds(piece(i));
    queue.push_back({bounds.m_min.x, i, true});
    queue.push_back({bounds.m_max.x + kMinGapBetweenPaths, i, false});
  }
  std::sort(queue.begin(), queue.end(), [](const Event &a, const Event &b) {
    if (a.x != b.x) {
      return a.x < b.x;
    }
    return a.isLeft != b.isLeft ? a.isLeft : a.key < b.key;
  });

  /// Chain that crosses the sweep line, with its vertical bounds
  struct ActiveChain {
    double top;
    double bottom;
    int key;
  };
  // In no particular order, so that adding and removing is fast
  std::vector<ActiveChain> status;
  // Index into `status` by key
  std::vector<size_t> statusIndices(size_t(chainCount), 0);

  // Still goes over all active chains every single time, which is slow if there
  // are thousands
  for (const auto &event : queue) {
    const auto key = size_t(event.key);
    if (!event.isLeft) {
      // Remove from sweepline, by moving the last one to its place
      const auto index = statusIndices[key];
      status[index] = status.back();
      statusIndices[size_t(status.back().key)] = index;
      status.pop_back();
      continue;
    }

    const PieceBounds bounds(piece(event.key));
    const ActiveChain added{bounds.m_min.y,
                            bounds.m_max.y + kMinGapBetweenPaths, event.key};
    for (const auto &active : status) {
      // Both cross the sweep line, so they always overlap in x
      if (added.top < active.bottom && active.top < added.bottom) {
        find_crossings(added.key, active.key);
      }
    }
    statusIndices[key] = status.size();
    status.push_back(added);
  }

  // Splitting a chain adds points, which can be close to the next one
  for (bool isSplit = true; isSplit;) {
    isSplit = false;
    for (const auto &junction : m_junctions) {
      isSplit |= separate(junction);
    }
  }

  m_store.create_parts();
  join_parts();

  for (const auto &crossing : m_crossings) {
    const auto pt = round(crossing);
    m_store.add_magnet(PointI(int64_t(pt.x), int64_t(pt.y)));
  }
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
/// It replaces the part of a curve that `curve` refers to.
///
/// `buffers` is only an argument to reuse its memory for the next segment.
static void process_segment(const Segment &urSeg,
                            const PathCookie &curve,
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
    add_segment_candidate(urSeg, from, to, t0, t1, curve, precision, buffers,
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
                                  const BooleanOptions &opts) {
  priv::Intersector(edgeStore, opts.m_flatten_tolerance).run();
  edgeStore.add_endpoints();
  edgeStore.sort_and_prune_pixels();
}

std::vector<StableSnapRound::SweepEvent>
StableSnapRound::create_sweep_event_queue(const EdgeStore &edgeStore,
                                          double precision) {
  std::vector<CookiedEdge> edges;

  const auto &pixels = edgeStore.pixel_set();
  const priv::PixelIndex index(pixels);

  // Usually two edges cross at a magnet, which splits both
  edges.reserve(edgeStore.pieces().size() + 2 * pixels.m_magnets.size());

  priv::SplitBuffers buffers;
  for (int i = 0; i < int(edgeStore.chain_count()); ++i) {
    const size_t begin = edges.size();
    for (const auto &part : edgeStore.parts_of(i)) {
      priv::process_segment({part.m_p0, part.m_pn}, edgeStore.cookie_of(part),
                            precision, index, buffers, edges);
    }

    // Twins have the same edges
    const size_t end = edges.size();
    edgeStore.visit_twins(i, [&](const CurvePart &first,
                                 const CurvePart &twin) {
      for (size_t k = begin; k < end; ++k) {
        const auto [segment, cookie] = edges[k];
        edges.push_back({twin.m_cookie.m_reverse ? segment.reversed() : segment,
                         twin.to_twin(first, cookie)});
      }
    });
  }

  return priv::sorted_queue(edges, precision);
}

}  // namespace flbool
