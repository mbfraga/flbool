// Copyright (C) 2026 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#include "fl_vertex_index.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <span>
#include <utility>
#include <variant>

#include "fl_curve_follower.h"
#include "fl_math.h"
#include "fl_path_graph_storage.h"

namespace flbool {

namespace {

/// Curves are halved this many times to find where a vertex is close to them.
/// The exact place is then found with Newton's method.
constexpr int kMaxDepth = 5;

/// Vertices are also sorted by y after checking this many candidates for each
/// of them. Checks are cheap, so with less than that, sorting takes longer than
/// it saves for shapes that are spread evenly.
constexpr size_t kMaxChecksPerVertex = 512;

bool isSamePlace(Point a, Point b, double maxDistance) {
  return length_squared_between_points(a, b) <= maxDistance * maxDistance;
}

/// Box around the control points, which the curve never leaves
template <typename CurveT>
Rect controlBox(const CurveT &c, double margin) {
  auto box = Rect::make_from_corners(c.p0(), c.pn());
  for (const auto &pt : c.points()) {
    box.enclose(pt);
  }
  return box.adjusted(-margin, -margin, margin, margin);
}

/// The part of `sorted` with a coordinate from `min` to `max`
std::span<const Point> findBetween(const std::vector<Point> &sorted,
                                   double Point::*axis,
                                   double min,
                                   double max) {
  const auto first = std::ranges::lower_bound(sorted, min, {}, axis);
  const auto last =
      std::ranges::upper_bound(first, sorted.end(), max, {}, axis);
  return {first, last};
}

/// Calls `visit` with a time in every part of a curve that may be close to `pt`
template <typename CurveT, typename Visitor>
void visitNear(const CurveT &part,
               double t0,
               double t1,
               Point pt,
               double maxDistance,
               Visitor &&visit,
               int depth = 0) {
  if (!controlBox(part, maxDistance).contains(pt)) {
    return;
  }
  const double middle = (t0 + t1) / 2;
  if (depth == kMaxDepth) {
    visit(middle);
    return;
  }
  const auto [first, second] = part.split_at_half();
  visitNear(first, t0, middle, pt, maxDistance, visit, depth + 1);
  visitNear(second, middle, t1, pt, maxDistance, visit, depth + 1);
}

}  // namespace

VertexIndex::VertexIndex(std::initializer_list<const RawGraph *> graphs) {
  size_t count = 0;
  for (const auto *graph : graphs) {
    count += graph->mNodes.size();
  }
  mByX.reserve(count);
  for (const auto *graph : graphs) {
    for (const auto &node : graph->mNodes) {
      mByX.push_back(node.pt());
    }
  }
  std::ranges::sort(mByX, lexicographically_less);
}

std::span<const Point> VertexIndex::find_candidates(const Rect &box) {
  const auto inX = findBetween(mByX, &Point::x, box.left(), box.right());
  if (mByY.empty()) {
    mCheckedCount += inX.size();
    if (mCheckedCount <= kMaxChecksPerVertex * mByX.size()) {
      return inX;
    }
    mByY = mByX;
    std::ranges::sort(mByY, [](const Point &a, const Point &b) {
      return a.y != b.y ? a.y < b.y : a.x < b.x;
    });
  }
  const auto inY = findBetween(mByY, &Point::y, box.top(), box.bottom());
  return inX.size() <= inY.size() ? inX : inY;
}

template <typename CurveT>
std::pair<bool, bool> VertexIndex::find_on(const CurveT &curve,
                                           double maxDistance,
                                           double maxEndDistance,
                                           std::vector<Split> &result) {
  result.clear();
  const auto box = controlBox(curve, maxEndDistance);
  // Including their own ones
  int startCount = 0;
  int endCount = 0;

  for (const Point &vertex : find_candidates(box)) {
    if (!box.contains(vertex)) {
      continue;
    }
    startCount += isSamePlace(vertex, curve.p0(), maxEndDistance);
    endCount += isSamePlace(vertex, curve.pn(), maxEndDistance);
    if (isSamePlace(vertex, curve.p0(), maxDistance) ||
        isSamePlace(vertex, curve.pn(), maxDistance)) {
      continue;
    }
    // More than once if the curve crosses itself there
    visitNear(curve, 0.0, 1.0, vertex, maxDistance, [&](double guess) {
      const double t = closest_time(curve, vertex, guess);
      if (is_inner_time(t) &&
          isSamePlace(vertex, curve.value_at(t), maxDistance)) {
        result.push_back({t, vertex});
      }
    });
  }

  std::sort(result.begin(), result.end(), [](const Split &a, const Split &b) {
    return a.mTime != b.mTime ? a.mTime < b.mTime
                              : lexicographically_less(a.mVertex, b.mVertex);
  });
  // The same one can be found from several guesses, and others may be almost
  // equal to it. Only keep both if the curve leaves the place in between.
  const auto last = std::unique(
      result.begin(), result.end(), [&](const Split &a, const Split &b) {
        return b.mTime - a.mTime <= FL_MIN_TIME_STEP ||
               (isSamePlace(a.mVertex, b.mVertex, maxDistance) &&
                isSamePlace(a.mVertex, curve.value_at((a.mTime + b.mTime) / 2),
                            maxDistance));
      });
  result.erase(last, result.end());
  return {startCount > 1, endCount > 1};
}

template std::pair<bool, bool> VertexIndex::find_on(const Bezier3 &,
                                                    double,
                                                    double,
                                                    std::vector<Split> &);
template std::pair<bool, bool> VertexIndex::find_on(const Conic &,
                                                    double,
                                                    double,
                                                    std::vector<Split> &);

CurveSplits::CurveSplits(const RawGraph &a,
                         const RawGraph &b,
                         double pixelSize) {
  VertexIndex vertices({&a, &b});
  const std::array graphs{&a, &b};
  std::vector<VertexIndex::Split> found;
  for (size_t path = 0; path < kPathCount; ++path) {
    const auto &graph = *graphs[path];
    auto &entries = mEntries[path];
    entries.reserve(graph.mEdges.size());
    for (EdgeId id = 0; graph.mayHaveEdge(id); ++id) {
      const size_t begin = mSplits.size();
      std::pair<bool, bool> isShared;
      if (!graph.edgeDataById(id).is_line()) {
        isShared = std::visit(
            [&](const auto &curve) {
              return vertices.find_on(curve, kMaxVertexDistance * pixelSize,
                                      kMaxTwinDistance * pixelSize, found);
            },
            curve_of(graph, id).to_cubic_or_conic());
        mSplits.insert(mSplits.end(), found.begin(), found.end());
      }
      entries.push_back(
          {begin, mSplits.size(), isShared.first, isShared.second});
    }
  }
  if (mSplits.empty()) {
    return;
  }

  // Vertices on a curve are shared with the parts that it is split into
  std::vector<Point> onCurves;
  onCurves.reserve(mSplits.size());
  for (const auto &split : mSplits) {
    onCurves.push_back(split.mVertex);
  }
  std::ranges::sort(onCurves, lexicographically_less);
  for (size_t path = 0; path < kPathCount; ++path) {
    const auto &graph = *graphs[path];
    auto isOnCurve = [&](NodeId id) {
      return std::ranges::binary_search(onCurves, graph.nodeById(id).pt(),
                                        lexicographically_less);
    };
    for (EdgeId id = 0; graph.mayHaveEdge(id); ++id) {
      auto &entry = mEntries[path][size_t(id)];
      if (entry.has_splits() || graph.edgeDataById(id).is_line()) {
        continue;
      }
      const auto &edge = graph.edgeById(id);
      entry.mIsStartShared = entry.mIsStartShared || isOnCurve(edge.mFrom);
      // Both are necessary
      entry.mIsEndShared =
          entry.mIsEndShared || (entry.mIsStartShared && isOnCurve(edge.mTo));
    }
  }
}

std::span<const VertexIndex::Split> CurveSplits::splits_of(int pathId,
                                                           int edgeId) const {
  const auto &entries = mEntries[size_t(pathId)];
  if (entries.empty()) {
    return {};
  }
  const auto &entry = entries[size_t(edgeId)];
  return std::span(mSplits).subspan(entry.mBegin, entry.mEnd - entry.mBegin);
}

bool CurveSplits::may_have_twin(int pathId, int edgeId) const {
  const auto &entries = mEntries[size_t(pathId)];
  if (entries.empty()) {
    return false;
  }
  const auto &entry = entries[size_t(edgeId)];
  return entry.has_splits() || (entry.mIsStartShared && entry.mIsEndShared);
}

}  // namespace flbool
