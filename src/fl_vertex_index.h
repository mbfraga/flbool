// Copyright (C) 2026 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#pragma once

#include <initializer_list>
#include <vector>

#include "fl_bezier.h"
#include "fl_geometry.h"

namespace flbool {

struct RawGraph;

/// Whether curves are split at the vertices that are on them, before they are
/// flattened.
///
/// The flattened lines are up to about a pixel away from a curve, so they can
/// miss the pixel of a vertex that is on it. The curve is then not split there,
/// and a result may run past the vertex and back: a notch.
///
/// Set to false to compare results or performance without it. Then the test
/// `cases_cut_pieces` is expected to fail.
inline constexpr bool kSplitCurvesAtVertices = true;

/// Vertices of all paths of an operation, to find those that are on a curve
class VertexIndex {
 public:
  struct Split {
    double mTime;
    Point mVertex;  ///< Not exactly on the curve
  };

  /// Without any vertices, so no curve is split
  VertexIndex() = default;

  explicit VertexIndex(std::initializer_list<const RawGraph *> graphs);

  /// Replaces `result` with the vertices up to `maxDistance` away from a curve,
  /// sorted by time. Leaves out those that are at the ends of the curve, or at
  /// the previous split.
  void find_on(const Bezier3 &curve,
               double maxDistance,
               std::vector<Split> &result) const;

 private:
  std::vector<Point> mVertices;  ///< Sorted by x, then by y
};

}  // namespace flbool
