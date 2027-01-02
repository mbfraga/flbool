// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#include "fl_intersector.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numeric>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "fl_edge_store.h"
#include "fl_geometry.h"
#include "fl_intersect_util.h"
#include "fl_path_graph_slivers.h"
#include "fl_radix_sort.h"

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

  /// Whether two pieces can be within `gap` of each other. Long diagonal ones
  /// have large bounds, but are not close to most of what is inside of them.
  ///
  /// Only looks along `b`, so that should not be the one that was just halved.
  /// Also looking along `a` rarely finds more, and takes longer where outlines
  /// are almost equal.
  [[nodiscard]] bool are_close(const Piece &a,
                               const PieceBounds &boundsA,
                               const Piece &b,
                               const PieceBounds &boundsB,
                               double gap) const;

  /// Whether `other` stays further than `gap` away from the straight line that
  /// `piece` is on or next to, all of it on the same side
  [[nodiscard]] bool is_beside(const Piece &piece,
                               const Piece &other,
                               double gap) const;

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

bool Intersector::is_beside(const Piece &piece,
                            const Piece &other,
                            double gap) const {
  // Distances are times the length of the line
  const auto d = piece.m_pn - piece.m_p0;
  const double from = cross_product(d, other.m_p0 - piece.m_p0);
  const double to = cross_product(d, other.m_pn - piece.m_p0);
  const double distance = std::min(std::abs(from), std::abs(to)) -
                          gap * (std::abs(d.x) + std::abs(d.y));
  if (distance <= 0 || (from > 0) != (to > 0)) {
    return false;  // Most are, so do not look at the curves for them
  }
  const double deviation =
      m_store.max_deviation(piece) + m_store.max_deviation(other);
  return distance * distance > deviation * deviation * length_squared(d);
}

bool Intersector::are_close(const Piece &a,
                            const PieceBounds &boundsA,
                            const Piece &b,
                            const PieceBounds &boundsB,
                            double gap) const {
  return boundsA.is_within(boundsB, gap) && !is_beside(b, a, gap);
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
  if (!are_close(chainA, boundsA, chainB, boundsB, gap)) {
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
  for (const int half : {halves, halves + 1}) {
    const PieceBounds bounds(piece(half));
    if (are_close(piece(half), bounds, piece(other), otherBounds, gap)) {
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
  // Counting sort by chain, `starts` is one ahead until all are placed
  std::vector<size_t> starts(m_store.chain_count() + 2, 0);
  for (const auto &neighbor : m_neighbors) {
    ++starts[size_t(neighbor.m_chain) + 2];
  }
  std::partial_sum(starts.begin(), starts.end(), starts.begin());
  std::vector<Neighbor> sorted(m_neighbors.size());
  for (const auto &neighbor : m_neighbors) {
    sorted[starts[size_t(neighbor.m_chain) + 1]++] = neighbor;
  }
  for (size_t chain = 0; chain < m_store.chain_count(); ++chain) {
    const auto neighbors = std::span(sorted).subspan(
        starts[chain], starts[chain + 1] - starts[chain]);
    if (neighbors.empty()) {
      continue;
    }
    std::sort(neighbors.begin(), neighbors.end(),
              [](const Neighbor &a, const Neighbor &b) {
                return a.m_other < b.m_other;
              });
    join_parts_of(int(chain), neighbors);
  }
}

/// Where the sweep line reaches a chain, or leaves it
struct Event {
  double x;
  int key;
  bool isLeft;
};

/// Sorts by x. For the same x, left events come first, then sorted by key.
///
/// Large queues are only sorted by x, and events with the same one stay in
/// order. So all left events have to be before the others, both sorted by key.
static void sort_events(std::vector<Event> &queue) {
  if (queue.size() < kMinRadixSize) {
    std::sort(queue.begin(), queue.end(), [](const Event &a, const Event &b) {
      if (a.x != b.x) {
        return a.x < b.x;
      }
      return a.isLeft != b.isLeft ? a.isLeft : a.key < b.key;
    });
    return;
  }

  // Integers with the same order as the doubles
  radix_sort(queue, [](const Event &event) {
    constexpr uint64_t kSign = uint64_t(1) << 63;
    const auto bits = std::bit_cast<uint64_t>(event.x + 0.0);  // -0 becomes 0
    return (bits & kSign) != 0 ? ~bits : bits | kSign;
  });
}

void Intersector::run() {
  const int chainCount = int(m_store.chain_count());
  m_neighbors.reserve(4 * size_t(chainCount));
  m_junctions.reserve(size_t(chainCount));
  m_points.reserve(64);
  m_crossings.reserve(32);

  // The sweep line passes from left to right. Chains stay active for a bit
  // longer, to also find those that are only close.
  // First all left events, then all others, see `sort_events`
  std::vector<Event> queue(2 * size_t(chainCount));
  for (int i = 0; i < chainCount; ++i) {
    const PieceBounds bounds(piece(i));
    queue[size_t(i)] = {bounds.m_min.x, i, true};
    queue[size_t(chainCount + i)] = {bounds.m_max.x + kMinGapBetweenPaths, i,
                                     false};
  }
  sort_events(queue);

  /// Chain that crosses the sweep line, with its vertical bounds
  struct ActiveChain {
    double top;
    double bottom;
    int key;
  };
  // In no particular order, so that adding and removing is fast
  std::vector<ActiveChain> status;
  status.reserve(64);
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

}  // namespace priv

void find_intersections(EdgeStore &edgeStore, double flattenTolerance) {
  priv::Intersector(edgeStore, flattenTolerance).run();
}

}  // namespace flbool
