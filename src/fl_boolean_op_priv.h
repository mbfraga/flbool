// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#pragma once

#include <optional>
#include <vector>

#include "../include/flbool/fl_base_types.h"
#include "fl_curve.h"
#include "fl_edge_store.h"
#include "fl_geometry.h"
#include "fl_path_graph.h"
#include "fl_stable_snap_round.h"

namespace flbool {

/// Whether a region with this winding number is inside of the path
[[nodiscard]] inline bool is_inside(int winding,
                                    WindingOperator windingOperator) {
  switch (windingOperator) {
    case WindingOperator::NonZero:
      return winding != 0;
    case WindingOperator::EvenOdd:
      return (winding & 1) != 0;
    case WindingOperator::Positive:
      return winding > 0;
    case WindingOperator::Negative:
      return winding < 0;
  }
  return false;
}

[[nodiscard]] Curve curve_of(const RawGraph &graph, EdgeId id);

/// Box around the curves, not the control points. Null if there are no edges.
[[nodiscard]] std::optional<Rect> bounds_of(const RawGraph &graph);

/// Whether the result is empty for sure, without computing it: an intersection
/// of paths with bounds that do not overlap.
///
/// Rounding can not change that. It keeps the order of coordinates, so outlines
/// can meet, but not cross. This relies on the outside of a path never being
/// inside of it, which is true for every `WindingOperator`. Inverse fills would
/// break it.
[[nodiscard]] bool is_trivially_empty(const RawGraph &a,
                                      const RawGraph &b,
                                      const BooleanOptions &opts);

RawGraph boolean_op(const RawGraph &a,
                    const RawGraph &b,
                    const BooleanOptions &opts);

/// Reads all paths, and does all steps but the last one: what is left is to
/// combine `a` and `b`, with the operator and windings that are then in `opts`.
/// Null paths are ignored, and a single one is combined with nothing.
BooleanStatus prepare_last_step(const std::vector<const IPathSource *> &paths,
                                BooleanOptions &opts,
                                RawGraph &a,
                                RawGraph &b);

/// All of an operation except for stitching. The graph has no edges if the
/// result is empty.
CookieGraph create_result_graph(EdgeStore &edgeStore,
                                const RawGraph &a,
                                const RawGraph &b,
                                const BooleanOptions &opts);

// Steps of the above, only separate so that they can be timed

/// Splits the curves of both paths into lines and monotonic quads
EdgeStore create_edge_store(const RawGraph &a,
                            const RawGraph &b,
                            const BooleanOptions &opts);

/// Creates the edges of the result, with cookies instead of curves.
///
/// @param[in] queue - see `StableSnapRound::create_sweep_event_queue`
CookieGraph sweep(const std::vector<StableSnapRound::SweepEvent> &queue,
                  const BooleanOptions &opts);

/// Part of a curve that is clipped, between two places where it is split
struct LinePiece {
  int m_curve_index;
  TimeRange m_range;  ///< Along the curve
  Point m_from;       ///< In the direction of the curve
  Point m_to;
  bool m_is_kept;
};

/// The same for lines that are clipped, instead of an area. They have to be the
/// first path of the edge store, and the area the second one. Returns all
/// pieces, in no particular order.
std::vector<LinePiece> sweep_lines(
    const std::vector<StableSnapRound::SweepEvent> &queue,
    const EdgeStore &edgeStore,
    WindingOperator areaWinding,
    ClipSide side);

[[nodiscard]] bool has_valid_tolerances(const BooleanOptions &opts);

/// Largest coordinate that an operation can handle
[[nodiscard]] double max_coordinate(const BooleanOptions &opts);

}  // namespace flbool
