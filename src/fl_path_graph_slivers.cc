// Copyright (C) 2026 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#include "fl_path_graph_slivers.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <limits>
#include <numeric>
#include <span>
#include <utility>
#include <variant>
#include <vector>

#include "fl_assert.h"
#include "fl_geometry.h"

namespace flbool {

namespace {

/// Slivers are at most this wide everywhere, in pixels of the snap rounding
/// grid. The same as how far stitching may move an outline.
constexpr double kMaxSliverWidthPixels = 4.0;

/// Largest width of a sliver, relative to the size of the figures that it comes
/// from. Otherwise the result of small figures would be a sliver as a whole.
constexpr double kMaxRelativeSliverWidth = 1.0 / 16.0;

/// Size of the figure that each edge of a path belongs to
std::vector<double> findFigureSizes(const RawGraph &path) {
  // Every node refers to another one of its figure, or to itself
  std::vector<size_t> parents(path.mNodes.size());
  std::iota(parents.begin(), parents.end(), size_t(0));
  auto figureOf = [&parents](NodeId node) {
    auto i = size_t(node);
    while (parents[i] != i) {
      i = parents[i] = parents[parents[i]];
    }
    return i;
  };
  for (const auto &edge : path.mEdges) {
    parents[figureOf(edge.mFrom)] = figureOf(edge.mTo);
  }

  constexpr double kInf = std::numeric_limits<double>::infinity();
  struct Box {
    void enclose(Point pt) {
      min = {std::min(min.x, pt.x), std::min(min.y, pt.y)};
      max = {std::max(max.x, pt.x), std::max(max.y, pt.y)};
    }
    Point min{kInf, kInf};
    Point max{-kInf, -kInf};
  };
  std::vector<Box> boxes(path.mNodes.size());
  for (size_t i = 0; i < path.mEdges.size(); ++i) {
    const auto [from, to] = path.mEdges[i];
    auto &box = boxes[figureOf(from)];
    box.enclose(path.nodeById(from).pt());
    box.enclose(path.nodeById(to).pt());
    // Control points are close enough to the size of a curve
    const auto &details = path.mEdgeData[i].mCtrl.m_details;
    if (const auto *quad = std::get_if<Bezier2::Cmds>(&details)) {
      box.enclose(*quad);
    } else if (const auto *cubic = std::get_if<Bezier3::Cmds>(&details)) {
      box.enclose(cubic->m_p0);
      box.enclose(cubic->m_p1);
    }
  }

  std::vector<double> sizes;
  sizes.reserve(path.mEdges.size());
  for (const auto &edge : path.mEdges) {
    const auto &box = boxes[figureOf(edge.mFrom)];
    sizes.push_back(std::max(box.max.x - box.min.x, box.max.y - box.min.y));
  }
  return sizes;
}

/// Decides how thin a sliver has to be
struct Limits {
  /// Largest width for a sliver that has this edge
  [[nodiscard]] double maxWidth(const PathCookie &cookie) const {
    const auto path = size_t(cookie.m_path_id);
    const auto curve = size_t(cookie.m_curve_index);
    if (path >= mFigureSizes.size() || curve >= mFigureSizes[path].size()) {
      FL_ASSERT(false);
      return 0;
    }
    return std::min(mMaxWidth,
                    kMaxRelativeSliverWidth * mFigureSizes[path][curve]);
  }

  double mMaxWidth;
  std::array<std::vector<double>, 2> mFigureSizes;  ///< By path and curve
  bool mOnlyGaps;  ///< Whether to keep regions that are part of the result
};

/// Consecutive edges that come from one path, without other edges at the nodes
/// between them
struct Side {
  int mPathId;
  NodeId mFrom;
  NodeId mTo;
  std::span<const EdgeId> mEdges;
};

/// All sides of a graph
struct Sides {
  std::vector<EdgeId> mEdges;
  std::vector<Side> mSides;  ///< Refer to `mEdges`
};

int pathIdOf(const PathGraph &g, EdgeId id) {
  const auto *cookie =
      std::get_if<PathCookie>(&g.edgeDataById(id).mCtrl.m_details);
  FL_ASSERT(cookie);
  return cookie ? cookie->m_path_id : -1;
}

/// Finds all sides, except for loops that come from a single path
Sides findSides(const PathGraph &g) {
  const auto &lists = g.adjacencyLists();
  auto isInsideSide = [&](NodeId node) {
    const auto &incoming = lists.incomingEdges(node);
    const auto &outgoing = lists.outgoingEdges(node);
    return incoming.size() == 1 && outgoing.size() == 1 &&
           pathIdOf(g, incoming.front().mEdgeId) ==
               pathIdOf(g, outgoing.front().mEdgeId);
  };

  Sides result;
  const auto &edges = g.rawGraph().mEdges;
  result.mEdges.reserve(edges.size());  // The sides need it to stay in place
  for (EdgeId id = 0; size_t(id) < edges.size(); ++id) {
    const NodeId from = edges[size_t(id)].mFrom;
    if (isInsideSide(from)) {
      continue;
    }
    const size_t start = result.mEdges.size();
    result.mEdges.push_back(id);
    NodeId to = edges[size_t(id)].mTo;
    while (isInsideSide(to)) {
      const EdgeId next = lists.outgoingEdges(to).front().mEdgeId;
      result.mEdges.push_back(next);
      to = edges[size_t(next)].mTo;
    }
    result.mSides.push_back(
        {pathIdOf(g, id), from, to, std::span(result.mEdges).subspan(start)});
  }
  return result;
}

std::vector<Point> pointsOf(const PathGraph &g, const Side &side) {
  std::vector<Point> points{g.nodeById(side.mFrom).pt()};
  for (const EdgeId id : side.mEdges) {
    points.push_back(g.nodeById(g.edgeById(id).mTo).pt());
  }
  return points;
}

/// Whether every point is close to the line through `line`, in the same order.
/// Edges are not flattened again, as they are almost straight before stitching.
bool isCloseTo(const std::vector<Point> &points,
               const std::vector<Point> &line,
               double maxDistance) {
  size_t i = 0;
  return std::ranges::all_of(points, [&](const Point &pt) {
    while (i + 1 < line.size() &&
           distance_squared_to_segment(pt, line[i], line[i + 1]) >
               maxDistance * maxDistance) {
      ++i;
    }
    return i + 1 < line.size();
  });
}

/// Whether the result is inside of the loop, instead of around it
bool isRegion(const std::vector<Point> &a, const std::vector<Point> &b) {
  // Relative to a point of the loop, for precision
  const auto origin = a.front();
  double area = 0;
  for (const auto *points : {&a, &b}) {
    for (size_t i = 1; i < points->size(); ++i) {
      area += cross_product((*points)[i - 1] - origin, (*points)[i] - origin);
    }
  }
  return area > 0;
}

bool isSliver(const PathGraph &g,
              const Side &a,
              const Side &b,
              const Limits &limits) {
  if (a.mPathId == b.mPathId || a.mFrom != b.mTo || a.mTo != b.mFrom) {
    return false;
  }
  double maxWidth = limits.mMaxWidth;
  for (const auto &side : {a, b}) {
    for (const EdgeId id : side.mEdges) {
      if (const auto *cookie =
              std::get_if<PathCookie>(&g.edgeDataById(id).mCtrl.m_details)) {
        maxWidth = std::min(maxWidth, limits.maxWidth(*cookie));
      }
    }
  }

  const auto pointsA = pointsOf(g, a);
  auto pointsB = pointsOf(g, b);
  if (limits.mOnlyGaps && isRegion(pointsA, pointsB)) {
    return false;
  }
  std::ranges::reverse(pointsB);
  return isCloseTo(pointsA, pointsB, maxWidth) &&
         isCloseTo(pointsB, pointsA, maxWidth);
}

/// Edges of all slivers. Both sides of a sliver go around it, so every node
/// keeps as many edges in as out without them.
std::vector<EdgeId> findSliverEdges(const PathGraph &g, const Limits &limits) {
  auto [sideEdges, sides] = findSides(g);
  // To find the sides that go back from the end of another one
  std::ranges::sort(sides, {}, &Side::mFrom);

  std::vector<EdgeId> edges;
  std::vector<bool> isUsed(sides.size(), false);
  for (size_t i = 0; i < sides.size(); ++i) {
    for (const auto &other :
         std::ranges::equal_range(sides, sides[i].mTo, {}, &Side::mFrom)) {
      const auto j = size_t(&other - sides.data());
      if (!isUsed[i] && !isUsed[j] && isSliver(g, sides[i], other, limits)) {
        isUsed[i] = isUsed[j] = true;
        for (const auto &side : {sides[i], other}) {
          edges.insert(edges.end(), side.mEdges.begin(), side.mEdges.end());
        }
      }
    }
  }
  return edges;
}

}  // namespace

PathGraph remove_slivers(PathGraph graph,
                         const RawGraph &a,
                         const RawGraph &b,
                         const BooleanOptions &opts) {
  const Limits limits{kMaxSliverWidthPixels * opts.m_snap_round_tolerance,
                      {findFigureSizes(a), findFigureSizes(b)},
                      opts.m_operator == BooleanOperator::Union};

  // Without a sliver, the sides next to it may turn out to be another one
  while (true) {
    const auto slivers = findSliverEdges(graph, limits);
    if (slivers.empty()) {
      return graph;
    }

    std::vector<bool> isRemoved(graph.rawGraph().mEdges.size(), false);
    for (const EdgeId id : slivers) {
      isRemoved[size_t(id)] = true;
    }
    RawGraph rest;
    rest.mNodes = graph.rawGraph().mNodes;
    for (EdgeId id = 0; graph.rawGraph().mayHaveEdge(id); ++id) {
      if (!isRemoved[size_t(id)]) {
        const auto [from, to] = graph.edgeById(id);
        rest.add_edge(from, to, graph.edgeDataById(id).mCtrl);
      }
    }
    graph = PathGraph(std::move(rest));
  }
}

}  // namespace flbool
