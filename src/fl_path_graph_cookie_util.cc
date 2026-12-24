// Copyright (C) 2026 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#include "fl_path_graph_cookie_util.h"

#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "fl_assert.h"
#include "fl_curve.h"
#include "fl_edge_store.h"
#include "fl_geometry.h"

namespace flbool {

namespace {

/// Largest part of a curve that may be missing between two stitched pieces, in
/// pixels of the snap rounding grid.
///
/// Pieces that collapse into a single pixel are dropped, so consecutive pieces
/// do not always share the exact same time. A few pixels leave room for the
/// difference between the original curve and its flattened version.
constexpr double kMaxStitchGapPixels = 4.0;

/// How far apart the control points of equal curves may be, in pixels. Only
/// leaves room for rounding errors.
constexpr double kSameCurveEpsilonPixels = 1e-8;

/// Piece of an original curve that an edge refers to
struct CurvePiece {
  /// Time range along the direction in which the edge traverses the curve
  [[nodiscard]] TimeRange orientedRange() const {
    return mCookie->m_reverse ? TimeRange{1.0 - mRange.t1, 1.0 - mRange.t0}
                              : mRange;
  }

  /// The whole original curve, in the direction of the edge
  [[nodiscard]] Curve orientedCurve() const {
    return mCookie->m_reverse ? mCurve->reversed() : *mCurve;
  }

  const Curve *mCurve = nullptr; ///< Null if the cookie is not valid
  const PathCookie *mCookie = nullptr;
  TimeRange mRange; ///< Along the original curve
};

CurvePiece findPiece(const EdgeData &data, const EdgeStore &edgeStore) {
  if (const auto *cookie = std::get_if<PathCookie>(&data.mCtrl.m_details)) {
    if (const auto *original = edgeStore.curve_data_at(cookie->m_path_id,
                                                       cookie->m_curve_index)) {
      if (const auto range = original->time_range_at(cookie->m_split_index,
                                                     cookie->m_time_range)) {
        return {&original->m_curve, cookie, *range};
      }
    }
  }
  FL_ASSERT(false);
  return {};
}

/// Falls back to a line if the piece is not valid
CurveCtrl pieceControl(const CurvePiece &piece) {
  if (!piece.mCurve) {
    return CurveCtrl::make_line();
  }
  const auto curve =
      piece.mCurve->split_between(piece.mRange.t0, piece.mRange.t1);
  return (piece.mCookie->m_reverse ? curve.reversed() : curve).curveControl();
}

/// Curve from the start of `first` to the end of `last`. Both have to be valid
/// pieces of the same curve.
CurveCtrl stitchedControl(const CurvePiece &first, const CurvePiece &last) {
  const double t0 = first.orientedRange().t0;
  const double t1 = last.orientedRange().t1;
  const auto curve = first.orientedCurve();
  if (t0 > 0.0 || t1 < 1.0) {
    return curve.split_between(t0, t1).curveControl();
  }
  return curve.curveControl();
}

bool isSmallerThan(const Curve &curve, double maxSize) {
  // Control points enclose the curve
  return std::visit(
      [maxSize](const auto &c) {
        Rect box = Rect::make_from_corners(c.p0(), c.pn());
        using T = std::decay_t<decltype(c)>;
        if constexpr (!std::is_same_v<T, Bezier1>) {
          box.enclose(c.p1());
        }
        if constexpr (std::is_same_v<T, Bezier3>) {
          box.enclose(c.p2());
        }
        return box.width() <= maxSize && box.height() <= maxSize;
      },
      curve.data());
}

/// Whether `back` continues the same curve right where `front` ends.
///
/// Sharing a node is not enough: if the operation drops the loop of a
/// self-crossing curve, then the pieces before and after it are connected, but
/// merging them would bring the loop back.
bool areContiguous(const CurvePiece &front, const CurvePiece &back,
                   double pixelSize) {
  if (!front.mCurve || !back.mCurve) {
    return false;
  }

  const auto comp =
      front.mCurve == back.mCurve
          ? CurveComp::e_SAME
          : front.mCurve->compare(*back.mCurve,
                                  kSameCurveEpsilonPixels * pixelSize);
  if (comp == CurveComp::e_DIFFERENT) {
    return false;
  }

  // Both have to traverse the curve in the same direction
  const bool isSameDirection =
      front.mCookie->m_reverse == back.mCookie->m_reverse;
  if (isSameDirection != (comp == CurveComp::e_SAME)) {
    return false;
  }

  const double frontEnd = front.orientedRange().t1;
  const double backStart = back.orientedRange().t0;

  if (epsilon_equals(frontEnd, backStart)) {
    return true;
  }

  // Going back in time is not a gap. In curves of a few pixels, this could
  // otherwise connect the end of a curve to its start.
  if (backStart < frontEnd) {
    return false;
  }

  return isSmallerThan(front.orientedCurve().split_between(frontEnd, backStart),
                       kMaxStitchGapPixels * pixelSize);
}

RawGraph replaceAll(const RawGraph &g, const EdgeStore &edgeStore) {
  RawGraph result = g;
  for (auto &data : result.mEdgeData) {
    data.mCtrl = pieceControl(findPiece(data, edgeStore));
  }
  return result;
}

RawGraph stitchAll(const RawGraph &g, const AdjacencyLists &adjacencyLists,
                   const EdgeStore &edgeStore, double pixelSize) {
  std::vector<CurvePiece> pieces;
  pieces.reserve(g.mEdges.size());
  for (const auto &data : g.mEdgeData) {
    pieces.push_back(findPiece(data, edgeStore));
  }

  RawGraph result;
  std::vector<NodeId> nodeMap(g.mNodes.size(), -1);
  auto mapNode = [&](NodeId id) {
    auto &newId = nodeMap[size_t(id)];
    if (newId < 0) {
      newId = result.add_node(g.nodeById(id).pt());
    }
    return newId;
  };

  std::vector<bool> visited(g.mEdges.size(), false);

  // The only edge of a list if it was not visited, otherwise -1. Nodes with
  // more edges have to stay.
  auto onlyUnvisited = [&visited](const std::vector<Adjacency> &edges) {
    return edges.size() == 1 && !visited[size_t(edges.front().mEdgeId)]
               ? edges.front().mEdgeId
               : -1;
  };

  for (size_t i = 0; i < g.mEdges.size(); ++i) {
    if (visited[i]) {
      continue;
    }
    visited[i] = true;

    // Extend in both directions for as long as the curve continues
    size_t first = i;
    size_t last = i;

    while (true) {
      const EdgeId prev =
          onlyUnvisited(adjacencyLists.incomingEdges(g.mEdges[first].mFrom));
      if (prev < 0 ||
          !areContiguous(pieces[size_t(prev)], pieces[first], pixelSize)) {
        break;
      }
      first = size_t(prev);
      visited[first] = true;
    }

    while (true) {
      const EdgeId next =
          onlyUnvisited(adjacencyLists.outgoingEdges(g.mEdges[last].mTo));
      if (next < 0 ||
          !areContiguous(pieces[last], pieces[size_t(next)], pixelSize)) {
        break;
      }
      last = size_t(next);
      visited[last] = true;
    }

    // One at a time, since a stitched loop starts and ends at the same node
    const NodeId from = mapNode(g.mEdges[first].mFrom);
    const NodeId to = mapNode(g.mEdges[last].mTo);
    result.add_edge(from, to,
                    first == last
                        ? pieceControl(pieces[first])
                        : stitchedControl(pieces[first], pieces[last]));
  }

  return result;
}

} // namespace

RawGraph PathGraphCookieUtil::replaceCookies(const PathGraph &g,
                                             const EdgeStore &edgeStore,
                                             bool stitchSegments,
                                             double pixelSize) {
  if (!stitchSegments) {
    return replaceAll(g.rawGraph(), edgeStore);
  }
  return stitchAll(g.rawGraph(), g.adjacencyLists(), edgeStore, pixelSize);
}

} // namespace flbool
