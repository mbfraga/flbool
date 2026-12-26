// Copyright (C) 2026 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#include <algorithm>
#include <cstddef>
#include <span>
#include <utility>
#include <vector>

#include "../include/flbool/fl_boolean_op.h"
#include "fl_boolean_op_priv.h"
#include "fl_edge_store.h"
#include "fl_path_graph.h"
#include "fl_path_graph_storage.h"
#include "fl_stable_snap_round.h"

namespace flbool {

namespace {

/// Adds what is kept of a figure to `result`, with its own nodes.
///
/// Dropped pieces are still in `pieces`, so those that are next to each other
/// belong together.
void addFigure(std::span<LinePiece> pieces,
               bool isClosed,
               const EdgeStore &edgeStore,
               RawGraph &result) {
  if (isClosed) {
    // Start after a cut, the figure may go on over its start
    const auto cut = std::ranges::find(pieces, false, &LinePiece::m_is_kept);
    if (cut != pieces.end()) {
      isClosed = false;
      std::ranges::rotate(pieces, cut);
    }
  }

  NodeId start = -1;
  NodeId current = -1;
  for (size_t i = 0; i < pieces.size(); ++i) {
    if (!pieces[i].m_is_kept) {
      current = -1;
      continue;
    }
    if (current < 0) {
      start = current = result.add_node(pieces[i].m_from);
    }

    // Join all pieces of the same curve, unless it starts again
    auto [t0, t1] = pieces[i].m_range;
    const int curveIndex = pieces[i].m_curve_index;
    while (i + 1 < pieces.size() && pieces[i + 1].m_is_kept &&
           pieces[i + 1].m_curve_index == curveIndex &&
           pieces[i + 1].m_range.t0 > t0) {
      t1 = pieces[++i].m_range.t1;
    }

    const bool isBackAtStart = isClosed && i + 1 == pieces.size();
    const NodeId to = isBackAtStart ? start : result.add_node(pieces[i].m_to);
    const auto &[curve, source] = *edgeStore.curve_at({0, curveIndex});
    result.add_edge(current, to,
                    {curve.split_between(t0, t1).curveControl(),
                     {source.m_path, source.m_command, t0, t1}});
    current = to;
  }
}

}  // namespace

BooleanStatus clip_lines(const IPathSource &lines,
                         const IPathSource &area,
                         ClipSide side,
                         const BooleanOptions &opts,
                         IPathSink *result) {
  if (!result) {
    return BooleanStatus::NoResult;
  }
  if (!has_valid_tolerances(opts)) {
    return BooleanStatus::InvalidTolerance;
  }
  const auto lineGraph =
      RawGraph::build_from_source(lines, 0, OpenFigures::Keep);
  const auto areaGraph = RawGraph::build_from_source(area, 1);
  if (!lineGraph.is_within(max_coordinate(opts)) ||
      !areaGraph.is_within(max_coordinate(opts))) {
    return BooleanStatus::InvalidCoordinate;
  }

  auto edgeStore = create_edge_store(lineGraph, areaGraph, opts);
  StableSnapRound::run_partial(edgeStore, opts.m_flatten_tolerance);
  auto pieces = sweep_lines(StableSnapRound::create_sweep_event_queue(
                                edgeStore, 1.0 / opts.m_snap_round_tolerance),
                            edgeStore, opts.m_winding_opA, side);
  // In the order in which they are drawn
  std::ranges::sort(pieces, {}, [](const LinePiece &piece) {
    return std::pair(piece.m_curve_index, piece.m_range.t0);
  });

  // The edges of a figure are one after the other
  RawGraph kept;
  const auto &edges = lineGraph.mEdges;
  auto rest = std::span(pieces);
  for (size_t first = 0, last = 0; first < edges.size(); first = last) {
    do {
      ++last;
    } while (last < edges.size() && edges[last].mFrom == edges[last - 1].mTo);

    const auto end = std::ranges::lower_bound(rest, int(last), {},
                                              &LinePiece::m_curve_index);
    const auto count = size_t(end - rest.begin());
    addFigure(rest.first(count), edges[last - 1].mTo == edges[first].mFrom,
              edgeStore, kept);
    rest = rest.subspan(count);
  }
  PathGraph(std::move(kept)).write_to_sink(*result);
  return BooleanStatus::Ok;
}

}  // namespace flbool
