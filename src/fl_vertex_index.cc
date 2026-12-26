// Copyright (C) 2026 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#include "fl_vertex_index.h"

#include <algorithm>
#include <cstddef>

#include "fl_curve_follower.h"
#include "fl_math.h"
#include "fl_path_graph_storage.h"

namespace flbool {

namespace {

/// Curves are halved this many times to find where a vertex is close to them.
/// The exact place is then found with Newton's method.
constexpr int kMaxDepth = 5;

bool isSamePlace(Point a, Point b, double maxDistance) {
  return length_squared_between_points(a, b) <= maxDistance * maxDistance;
}

/// Box around the control points, which the curve never leaves
Rect controlBox(const Bezier3 &c, double margin) {
  auto box = Rect::make_from_corners(c.p0(), c.pn());
  box.enclose(c.p1());
  box.enclose(c.p2());
  return box.adjusted(-margin, -margin, margin, margin);
}

/// Calls `visit` with a time in every part of a curve that may be close to `pt`
template <typename Visitor>
void visitNear(const Bezier3 &part,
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
  mVertices.reserve(count);
  for (const auto *graph : graphs) {
    for (const auto &node : graph->mNodes) {
      mVertices.push_back(node.pt());
    }
  }
  std::sort(mVertices.begin(), mVertices.end(), lexicographically_less);
}

void VertexIndex::find_on(const Bezier3 &curve,
                          double maxDistance,
                          std::vector<Split> &result) const {
  result.clear();
  const auto box = controlBox(curve, maxDistance);

  auto it = std::lower_bound(
      mVertices.begin(), mVertices.end(), box.left(),
      [](const Point &vertex, double x) { return vertex.x < x; });
  for (; it != mVertices.end() && it->x <= box.right(); ++it) {
    const Point vertex = *it;
    if (!box.contains(vertex) || isSamePlace(vertex, curve.p0(), maxDistance) ||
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
}

}  // namespace flbool
