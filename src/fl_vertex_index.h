// Copyright (C) 2026 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#pragma once

#include <array>
#include <cstddef>
#include <initializer_list>
#include <span>
#include <utility>
#include <vector>

#include "fl_bezier.h"
#include "fl_curve_base_types.h"
#include "fl_geometry.h"

namespace flbool {

struct RawGraph;

/// How far a vertex can be from a curve that is split at it, in pixels. Has to
/// allow for vertices that were rounded to a few digits. If it is too large,
/// the splits move curves that are only close to each other.
inline constexpr double kMaxVertexDistance = 0.1;

/// How far apart the control points of twins can be, in pixels, see `CurvePart`
inline constexpr double kMaxTwinDistance = 0.5;

/// Whether curves are split at the vertices that are on them, before they are
/// flattened. Only then are equal curves shared, see `CurvePart`.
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

  explicit VertexIndex(std::initializer_list<const RawGraph *> graphs);

  /// Replaces `result` with the vertices up to `maxDistance` away from a curve,
  /// sorted by time. Leaves out those that are at the ends of the curve, or at
  /// the previous split.
  ///
  /// Returns whether another vertex is up to `maxEndDistance` away from the
  /// start of the curve, and the same for its end. That distance can not be
  /// less than `maxDistance`.
  ///
  /// Only for `Bezier3` and `Conic`.
  template <typename CurveT>
  std::pair<bool, bool> find_on(const CurveT &curve,
                                double maxDistance,
                                double maxEndDistance,
                                std::vector<Split> &result);

 private:
  /// Vertices with the x or y of a box, whichever are fewer
  std::span<const Point> find_candidates(const Rect &box);

  std::vector<Point> mByX;  ///< Sorted by x, then by y

  /// The same ones sorted by y, then by x. Otherwise curves above each other
  /// would all check every vertex. Most paths do not need it, so it is empty
  /// until enough candidates were checked to make up for sorting.
  std::vector<Point> mByY;
  size_t mCheckedCount = 0;  ///< Only counted until then
};

/// Where to split the curves of both paths, and which of them can be equal to
/// another one
class CurveSplits {
 public:
  /// No curve is split, or equal to another one
  CurveSplits() = default;

  CurveSplits(const RawGraph &a, const RawGraph &b, double pixelSize);

  /// Sorted by time
  [[nodiscard]] std::span<const VertexIndex::Split> splits_of(int pathId,
                                                              int edgeId) const;

  /// Whether another curve, or a part of one, may have the same ends as this
  /// one or a part of it. Most curves do not, so there is no need to compare
  /// them.
  [[nodiscard]] bool may_have_twin(int pathId, int edgeId) const;

 private:
  struct Entry {
    [[nodiscard]] bool has_splits() const { return mBegin != mEnd; }

    size_t mBegin;  ///< Of its splits
    size_t mEnd;
    bool mIsStartShared;  ///< Both only matter for curves without splits
    bool mIsEndShared;
  };
  std::vector<VertexIndex::Split> mSplits;
  std::array<std::vector<Entry>, kPathCount> mEntries;  ///< By path and edge
};

}  // namespace flbool
