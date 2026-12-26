// Copyright (C) 2026 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#include "fl_path_graph_cookie_util.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "fl_assert.h"
#include "fl_curve.h"
#include "fl_curve_follower.h"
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

/// How far a stitched curve may be from the pieces of the other path that it
/// replaces, in pixels. Where two outlines almost overlap, the result switches
/// between them all the time.
constexpr double kStitchTolerancePixels = 4.0;

/// How far apart the control points of equal curves may be, in pixels. Only
/// leaves room for rounding errors.
constexpr double kSameCurveEpsilonPixels = 1e-8;

/// Edge of the graph, with the part of an original curve that it refers to
struct CurvePiece {
  NodeId mFrom = -1;
  NodeId mTo = -1;
  Curve mCurve;  ///< The whole original curve, in the direction of the edge
  SegmentSource mSource;  ///< Of `mCurve`
  TimeRange mRange;       ///< Along `mCurve`
  int mPathId = -1;       ///< Operand that the curve belongs to
};

/// Edge for a part of the original curve of a piece
EdgeData partOf(const CurvePiece &piece, const TimeRange &range) {
  const auto &[path, command, t0, t1] = piece.mSource;
  return {piece.mCurve.split_between(range.t0, range.t1).curveControl(),
          {path, command, std::lerp(t0, t1, range.t0),
           std::lerp(t0, t1, range.t1)}};
}

CurvePiece findPiece(const RawCookieGraph &g,
                     EdgeId id,
                     const EdgeStore &edgeStore) {
  const auto [from, to] = g.edgeById(id);
  const auto &cookie = g.cookieById(id);
  const auto *original = edgeStore.curve_at(cookie);
  const auto range = edgeStore.time_range_at(cookie);
  if (original && range) {
    const auto &[curve, source] = *original;
    if (cookie.m_reverse) {
      return {from,
              to,
              curve.reversed(),
              {source.m_path, source.m_command, source.m_t1, source.m_t0},
              {1.0 - range->t1, 1.0 - range->t0},
              cookie.m_path_id};
    }
    return {from, to, curve, source, *range, cookie.m_path_id};
  }
  FL_ASSERT(false);
  return {
      from, to, Curve::make_line(g.nodeById(from).pt(), g.nodeById(to).pt()),
      {},   {}, -1};
}

/// Whether both are pieces of the same curve, or of equal ones, and traverse it
/// in the same direction
bool isSameCurve(const CurvePiece &a, const CurvePiece &b, double pixelSize) {
  return a.mCurve.compare(b.mCurve, kSameCurveEpsilonPixels * pixelSize) ==
         CurveComp::e_SAME;
}

/// Consecutive edges, without other edges at the nodes between them
struct Chain {
  std::span<CurvePiece> mPieces;
  bool mIsLoop = false;  ///< Whether it ends where it starts, at such a node
};

/// Every edge of a graph, sorted into chains that are as long as possible
struct ChainedPieces {
  std::vector<CurvePiece> mPieces;
  std::vector<Chain> mChains;  ///< Refer to `mPieces`
};

ChainedPieces findChains(const RawCookieGraph &g,
                         const AdjacencyLists &adjacencyLists,
                         const EdgeStore &edgeStore) {
  // The edge after a node if that has one edge in and one out, otherwise -1.
  // Nodes with more edges have to stay.
  auto edgeAfter = [&](NodeId node) {
    const auto outgoing = adjacencyLists.outgoingEdges(node);
    return outgoing.size() == 1 &&
                   adjacencyLists.incomingEdges(node).size() == 1
               ? outgoing.front()
               : -1;
  };

  ChainedPieces result;
  result.mPieces.reserve(
      g.mEdges.size());  // The chains need it to stay in place
  std::vector<bool> visited(g.mEdges.size(), false);

  auto addChain = [&](EdgeId id, bool isLoop) {
    const size_t start = result.mPieces.size();
    while (id >= 0 && !visited[size_t(id)]) {
      visited[size_t(id)] = true;
      result.mPieces.push_back(findPiece(g, id, edgeStore));
      id = edgeAfter(result.mPieces.back().mTo);
    }
    result.mChains.push_back(
        {std::span(result.mPieces).subspan(start), isLoop});
  };

  for (EdgeId id = 0; size_t(id) < g.mEdges.size(); ++id) {
    if (edgeAfter(g.edgeById(id).mFrom) < 0) {
      addChain(id, false);
    }
  }
  // Whatever is left has no start
  for (EdgeId id = 0; size_t(id) < g.mEdges.size(); ++id) {
    if (!visited[size_t(id)]) {
      addChain(id, true);
    }
  }
  return result;
}

/// Extends a piece along its original curve, for as long as the next pieces are
/// part of that curve, or belong to the other path and are close to it.
class PieceExtender {
 public:
  PieceExtender(const CurvePiece &piece, double pixelSize)
      : mPiece(piece),
        mPixelSize(pixelSize),
        mFollower(piece.mCurve, kStitchTolerancePixels * pixelSize),
        mStart{piece.mRange.t0},
        mEnd{piece.mRange.t1} {}

  /// Joins the next piece, or the previous one if going back. Returns false,
  /// without a change, if that is not possible.
  bool extend(const CurvePiece &next, bool isForward) {
    End &end = isForward ? mEnd : mStart;

    if (isSameCurve(mPiece, next, mPixelSize)) {
      const auto [t0, t1] = next.mRange;
      if (!isContiguous(end, isForward ? t0 : t1, isForward)) {
        return false;
      }
      end = {isForward ? t1 : t0, true};
      return true;
    }

    // Details within a path are never noise, only join what the other one adds
    if (next.mPathId == mPiece.mPathId) {
      return false;
    }

    const auto part = next.mCurve.split_between(next.mRange.t0, next.mRange.t1);
    const auto t = mFollower.follow(part, end.mT, isForward);
    if (t) {
      end = {*t, false};
    }
    return t.has_value();
  }

  [[nodiscard]] TimeRange range() const { return {mStart.mT, mEnd.mT}; }

 private:
  struct End {
    double mT;
    /// Whether the last piece is a part of the curve. Otherwise it is only
    /// close to it, and the time is an estimate.
    bool mIsExact = true;
  };

  /// Whether a piece that starts at `t` continues the curve right after `end`.
  ///
  /// Sharing a node is not enough: if the operation drops the loop of a
  /// self-crossing curve, then the pieces before and after it are connected,
  /// but merging them would bring the loop back.
  [[nodiscard]] bool isContiguous(const End &end,
                                  double t,
                                  bool isForward) const {
    if (epsilon_equals(end.mT, t)) {
      return true;
    }

    // Going back in time is not a gap. In curves of a few pixels, this could
    // otherwise connect the end of a curve to its start.
    if (isForward ? t < end.mT : t > end.mT) {
      return !end.mIsExact && mFollower.is_same_place(end.mT, t);
    }

    const auto gap = mPiece.mCurve.split_between(end.mT, t).bounds();
    return std::max(gap.width(), gap.height()) <=
           kMaxStitchGapPixels * mPixelSize;
  }

  const CurvePiece &mPiece;
  double mPixelSize;
  CurveFollower mFollower;
  End mStart;
  End mEnd;
};

/// Consecutive pieces of a chain that a single curve can replace
struct Run {
  const CurvePiece *mPiece;  ///< The one whose curve replaces them
  TimeRange mRange;          ///< Along that curve
  size_t mLast;              ///< Index of the last piece
};

/// Longest run along the curve of the piece at `index`. Null if that does not
/// reach back to `first`.
std::optional<Run> findRunAlong(std::span<const CurvePiece> pieces,
                                size_t index,
                                size_t first,
                                double pixelSize) {
  PieceExtender extender(pieces[index], pixelSize);
  for (size_t i = index; i > first; --i) {
    if (!extender.extend(pieces[i - 1], false)) {
      return {};
    }
  }
  size_t last = index;
  while (last + 1 < pieces.size() && extender.extend(pieces[last + 1], true)) {
    ++last;
  }
  return Run{&pieces[index], extender.range(), last};
}

/// Longest run that starts at `first`, along any of the curves in it
Run findLongestRun(std::span<const CurvePiece> pieces,
                   size_t first,
                   double pixelSize) {
  auto best = *findRunAlong(pieces, first, first, pixelSize);

  std::vector<const CurvePiece *> tried;
  // One further, as that curve may still include all pieces before it
  for (size_t i = first + 1; i <= best.mLast + 1 && i < pieces.size(); ++i) {
    // Other curves of the same path can not include the first piece
    if (pieces[i].mPathId == pieces[first].mPathId ||
        std::ranges::any_of(tried, [&](const CurvePiece *piece) {
          return isSameCurve(*piece, pieces[i], pixelSize);
        })) {
      continue;
    }
    tried.push_back(&pieces[i]);
    if (const auto run = findRunAlong(pieces, i, first, pixelSize);
        run && run->mLast > best.mLast) {
      best = *run;
    }
  }
  return best;
}

RawGraph replaceAll(const RawCookieGraph &g, const EdgeStore &edgeStore) {
  RawGraph result;
  result.mNodes = g.mNodes;
  result.mEdges.reserve(g.mEdges.size());
  result.mEdgeData.reserve(g.mEdges.size());
  for (EdgeId id = 0; g.mayHaveEdge(id); ++id) {
    const auto piece = findPiece(g, id, edgeStore);
    result.add_edge(piece.mFrom, piece.mTo, partOf(piece, piece.mRange));
  }
  return result;
}

RawGraph stitchAll(const RawCookieGraph &g,
                   const AdjacencyLists &adjacencyLists,
                   const EdgeStore &edgeStore,
                   double pixelSize) {
  RawGraph result;
  std::vector<NodeId> nodeMap(g.mNodes.size(), -1);
  auto mapNode = [&](NodeId id) {
    auto &newId = nodeMap[size_t(id)];
    if (newId < 0) {
      newId = result.add_node(g.nodeById(id).pt());
    }
    return newId;
  };

  const auto chained = findChains(g, adjacencyLists, edgeStore);
  for (const auto &[pieces, isLoop] : chained.mChains) {
    if (isLoop) {
      // Start where a run ends, or the first one could be split in two
      const auto run = findLongestRun(pieces, 0, pixelSize);
      std::ranges::rotate(pieces,
                          pieces.begin() + std::ptrdiff_t(run.mLast + 1));
    }

    for (size_t first = 0; first < pieces.size();) {
      const auto run = findLongestRun(pieces, first, pixelSize);
      // One at a time, since a stitched loop starts and ends at the same node
      const NodeId from = mapNode(pieces[first].mFrom);
      const NodeId to = mapNode(pieces[run.mLast].mTo);
      result.add_edge(from, to, partOf(*run.mPiece, run.mRange));
      first = run.mLast + 1;
    }
  }

  return result;
}

}  // namespace

RawGraph PathGraphCookieUtil::replaceCookies(const CookieGraph &g,
                                             const EdgeStore &edgeStore,
                                             bool stitchSegments,
                                             double pixelSize) {
  if (!stitchSegments) {
    return replaceAll(g.rawGraph(), edgeStore);
  }
  return stitchAll(g.rawGraph(), g.adjacencyLists(), edgeStore, pixelSize);
}

}  // namespace flbool
