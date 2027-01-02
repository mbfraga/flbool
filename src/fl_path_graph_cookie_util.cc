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
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "fl_assert.h"
#include "fl_curve.h"
#include "fl_curve_follower.h"
#include "fl_edge_store.h"
#include "fl_geometry.h"
#include "fl_path_graph_slivers.h"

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
constexpr double kStitchTolerancePixels = kMaxSliverWidthPixels;

/// How far apart the control points of equal curves may be, in pixels. Only
/// leaves room for rounding errors.
constexpr double kSameCurveEpsilonPixels = 1e-8;

/// How far a corner may move from the grid to its accurate place, in pixels.
/// Rounding and flattening move it by about one. If it is further away, it is
/// another corner, or a crossing at a small angle.
constexpr double kMaxCornerErrorPixels = 2.0;

/// The same if curves of different paths cross there, as the error along them
/// grows with 1 / sin(angle).
///
/// Curves of the same path have to use the lower limit. If the other path cuts
/// off the tip of a corner, then both sides of the tip end at the same node,
/// and their crossing would bring it back.
constexpr double kMaxCrossingErrorPixels = 100.0;

/// Square of the sine of the smallest angle where that is used, 1 degree. At
/// smaller ones, both sides of a tip can also come from different paths, if
/// those are almost equal.
constexpr double kMinSinSquaredOfFarCrossing = 3e-4;

/// The same, relative to the size of the smallest curve at the corner
constexpr double kMaxRelativeCornerError = 1.0 / 16.0;

/// Square of the sine of the smallest angle between two curves where their
/// crossing is well defined, about 0.06 degrees
constexpr double kMinSinSquaredOfCrossing = 1e-6;

/// Curves cross close to where the search starts, so this converges in 2 or 3
/// steps
constexpr int kMaxNewtonSteps = 8;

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
  if (original) {
    const auto range = cookie.m_time_range;
    const auto &[curve, source] = *original;
    if (cookie.m_reverse) {
      return {from,
              to,
              curve.reversed(),
              {source.m_path, source.m_command, source.m_t1, source.m_t0},
              {1.0 - range.t1, 1.0 - range.t0},
              cookie.m_path_id};
    }
    return {from, to, curve, source, range, cookie.m_path_id};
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

/// Edge of the stitched graph, before its curve is split
struct StitchedEdge {
  const CurvePiece *mPiece;
  TimeRange mRange;  ///< Along the curve of the piece
};

/// Moves the corners of a stitched graph from the grid to where they are on the
/// original curves: to the end of a curve, or to where two of them cross.
///
/// Otherwise the corners of a result are only almost on the curves they were
/// cut from, which leaves thin pieces if it is combined with those again.
class CornerRefiner {
 public:
  CornerRefiner(RawGraph &graph,
                std::vector<StitchedEdge> &edges,
                double pixelSize)
      : mGraph(graph), mEdges(edges), mPixelSize(pixelSize) {}

  void refineAll() {
    const AdjacencyLists adjacencyLists(mGraph);
    std::vector<End> ends;
    for (NodeId id = 0; mGraph.mayHaveNode(id); ++id) {
      ends.clear();
      for (const auto edge : adjacencyLists.incomingEdges(id)) {
        ends.push_back({&mEdges[size_t(edge)], true});
      }
      for (const auto edge : adjacencyLists.outgoingEdges(id)) {
        ends.push_back({&mEdges[size_t(edge)], false});
      }
      auto &node = mGraph.mNodes[size_t(id)];
      if (const auto corner = findCorner(ends, node.pt())) {
        node = Node{*corner};
        for (const auto &end : ends) {
          moveEnd(end, *corner);
        }
      }
    }
  }

 private:
  /// Where an edge touches a node
  struct End {
    StitchedEdge *mEdge;
    bool mIsLast;

    [[nodiscard]] const Curve &curve() const { return mEdge->mPiece->mCurve; }
    [[nodiscard]] double &time() const {
      return mIsLast ? mEdge->mRange.t1 : mEdge->mRange.t0;
    }
    [[nodiscard]] bool isEndOfCurve() const {
      return epsilon_equals(time(), mIsLast ? 1.0 : 0.0);
    }
    [[nodiscard]] Point endOfCurve() const {
      return std::visit(
          [this](const auto &c) { return mIsLast ? c.pn() : c.p0(); },
          curve().data());
    }
  };

  /// Whether a corner is close enough to where it was on the grid
  [[nodiscard]] bool isClose(std::span<const End> ends,
                             Point corner,
                             Point pt,
                             double maxErrorPixels) const {
    const double error = std::sqrt(length_squared_between_points(corner, pt));
    return error <= maxErrorPixels * mPixelSize &&
           std::ranges::all_of(ends, [&](const End &end) {
             const auto box = end.curve().bounds();
             return error <= kMaxRelativeCornerError *
                                 std::max(box.width(), box.height());
           });
  }

  /// Whether a crossing of `a` and `b` is the accurate place of a corner.
  /// `sinSq` is for the angle between them.
  [[nodiscard]] bool isCorner(std::span<const End> ends,
                              const End &a,
                              const End &b,
                              double sinSq,
                              Point crossing,
                              Point pt) const {
    if (isClose(ends, crossing, pt, kMaxCornerErrorPixels)) {
      return true;
    }
    return sinSq >= kMinSinSquaredOfFarCrossing &&
           a.mEdge->mPiece->mPathId != b.mEdge->mPiece->mPathId &&
           isClose(ends, crossing, pt, kMaxCrossingErrorPixels) &&
           std::ranges::all_of(ends, [&](const End &end) {
             return isBeforeOtherEnd(end, timeAt(end, crossing));
           });
  }

  [[nodiscard]] std::optional<Point> findCorner(std::span<const End> ends,
                                                Point pt) const {
    for (const auto &end : ends) {
      if (end.isEndOfCurve()) {
        const auto corner = end.endOfCurve();
        if (isClose(ends, corner, pt, kMaxCornerErrorPixels)) {
          return corner;
        }
      }
    }
    // Some may be parts of the same curve, so take those that cross at the
    // largest angle
    const End *a = nullptr;
    const End *b = nullptr;
    double maxSinSq = 0;
    for (size_t i = 0; i < ends.size(); ++i) {
      for (size_t j = i + 1; j < ends.size(); ++j) {
        const double sinSq = sinSquaredBetween(ends[i], ends[j]);
        if (sinSq > maxSinSq) {
          maxSinSq = sinSq;
          a = &ends[i];
          b = &ends[j];
        }
      }
    }
    if (maxSinSq < kMinSinSquaredOfCrossing) {
      return {};
    }
    const auto corner = findCrossing(*a, *b);
    return corner && isCorner(ends, *a, *b, maxSinSq, *corner, pt)
               ? corner
               : std::nullopt;
  }

  [[nodiscard]] static double sinSquaredBetween(const End &a, const End &b) {
    const auto direction = [](const End &end) {
      return std::visit(
          [&](const auto &c) { return derivativeAt(c, end.time()); },
          end.curve().data());
    };
    const auto va = direction(a);
    const auto vb = direction(b);
    const double cross = cross_product(va, vb);
    const double lengthsSq = length_squared(va) * length_squared(vb);
    return lengthsSq > 0 ? cross * cross / lengthsSq : 0.0;
  }

  [[nodiscard]] static std::optional<Point> findCrossing(const End &a,
                                                         const End &b) {
    return std::visit(
        [&](const auto &curveA, const auto &curveB) {
          return findCrossing(curveA, a.time(), curveB, b.time());
        },
        a.curve().data(), b.curve().data());
  }

  /// Crossing of two curves that is close to the given times
  template <typename A, typename B>
  [[nodiscard]] static std::optional<Point> findCrossing(const A &a,
                                                         double t,
                                                         const B &b,
                                                         double u) {
    for (int i = 0; i < kMaxNewtonSteps; ++i) {
      const auto va = derivativeAt(a, t);
      const auto vb = derivativeAt(b, u);
      const double det = cross_product(va, vb);
      if (det == 0.0) {
        return {};
      }
      const auto distance = valueAt(b, u) - valueAt(a, t);
      const double dt = cross_product(distance, vb) / det;
      const double du = cross_product(distance, va) / det;
      t += dt;
      u += du;
      if (!(t >= 0.0 && t <= 1.0 && u >= 0.0 && u <= 1.0)) {
        return {};
      }
      // Lines are done after a single step
      constexpr bool kAreLines =
          std::is_same_v<A, Bezier1> && std::is_same_v<B, Bezier1>;
      if (kAreLines ||
          std::max(std::abs(dt), std::abs(du)) <= FL_MIN_TIME_STEP) {
        return valueAt(a, t);
      }
    }
    return {};
  }

  template <typename T>
  [[nodiscard]] static Point derivativeAt(const T &curve, double t) {
    if constexpr (std::is_same_v<T, Bezier1>) {
      return curve.pn() - curve.p0();
    } else {
      return curve.derivative_at(t);
    }
  }

  template <typename T>
  [[nodiscard]] static Point valueAt(const T &curve, double t) {
    if constexpr (std::is_same_v<T, Bezier1>) {
      return curve.valueAt(t);
    } else {
      return curve.value_at(t);
    }
  }

  /// Time of the curve that is closest to a corner near its end
  [[nodiscard]] static double timeAt(const End &end, Point corner) {
    if (const auto *line = std::get_if<Bezier1>(&end.curve().data())) {
      const auto direction = line->pn() - line->p0();
      return dot_product(corner - line->p0(), direction) /
             length_squared(direction);
    }
    return std::visit(
        [&](const auto &curve) {
          return closest_time(curve, corner, end.time());
        },
        end.curve().to_cubic_or_conic());
  }

  /// Otherwise the edge would turn around if it ended at `t`
  [[nodiscard]] static bool isBeforeOtherEnd(const End &end, double t) {
    const auto [t0, t1] = end.mEdge->mRange;
    return end.mIsLast ? t > t0 : t < t1;
  }

  /// Without this, the control points and the source would still be those of
  /// the old corner
  void moveEnd(const End &end, Point corner) const {
    // An edge can also reach the end of its curve because it replaces pieces of
    // another one. If those cross at a small angle, then the corner can be far
    // away from there.
    const double maxError = kMaxCornerErrorPixels * mPixelSize;
    if (end.isEndOfCurve() &&
        length_squared_between_points(corner, end.endOfCurve()) <=
            maxError * maxError) {
      return;
    }
    const double t = timeAt(end, corner);
    if (isBeforeOtherEnd(end, t)) {
      end.time() = t;
    }
  }

  RawGraph &mGraph;
  std::vector<StitchedEdge> &mEdges;
  double mPixelSize;
};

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
  result.mNodes.reserve(g.mNodes.size());
  result.mEdges.reserve(g.mEdges.size());
  std::vector<StitchedEdge> edges;
  edges.reserve(g.mEdges.size());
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
      result.mEdges.push_back({from, to});
      edges.push_back({run.mPiece, run.mRange});
      first = run.mLast + 1;
    }
  }

  CornerRefiner(result, edges, pixelSize).refineAll();
  result.mEdgeData.reserve(edges.size());
  for (const auto &[piece, range] : edges) {
    result.mEdgeData.push_back(partOf(*piece, range));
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
