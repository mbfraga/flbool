// Copyright (C) 2026 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#include "fl_path_graph_cookie_util.h"

#include "fl_edge_store.h"

namespace flbool {

namespace priv {

struct MatchInfo {
  static MatchInfo different() { return {CurveComp::e_DIFFERENT, -1}; }

  static MatchInfo match(double newT) { return {CurveComp::e_SAME, newT}; }

  static MatchInfo revMatch(double newT) {
    return {CurveComp::e_REVERSE, newT};
  }

  CurveComp mLvl;
  double mNewT = -1.0;  ///< For now < 0 treated as invalid
};

struct CookiedEdge2 {
  operator bool() const { return mId >= 0; }

  EdgeId mId = -1;
  const Edge *mEdge = nullptr;
  const EdgeData *mEdgeData = nullptr;
  const PathCookie *mCookie = nullptr;
  const CurveStore *mOriginalSegment = nullptr;
};

struct ChainLink {
  struct Chunk {
    TimeRange mTr;
    Curve mCurveSegment;
  };

  operator bool() const { return mTrackingEdge; }

  inline const PathCookie *cookie() const { return mTrackingEdge.mCookie; }
  inline const CurveStore *originalSegment() const {
    return mTrackingEdge.mOriginalSegment;
  }

  CookiedEdge2 mTrackingEdge;
  mutable std::optional<Chunk> mChunk;
};

struct Chain {
  size_t size() const {
    size_t sz = mStart ? 1 : 0;
    sz += mEnd ? 1 : 0;
    return sz;
  }

  ChainLink mStart;
  ChainLink mEnd;
};

static int replaceWith(EdgeId edgeId, CurveCtrl ctrl, RawGraph &graph) {
  if (!graph.mayHaveEdge(edgeId)) {
    return FL_ERROR;
  }
  graph.mEdgeData[edgeId] = {ctrl};
  return FL_SUCCESS;
}

static int replaceWithFallback(EdgeId edgeId, RawGraph &graph) {
  if (!graph.mayHaveEdge(edgeId)) {
    return FL_ERROR;
  }
  graph.mEdgeData[edgeId] = {CurveCtrl::make_line()};
  return FL_SUCCESS;
}

/// Assumes edge is valid, and data holds cookie
static int replaceSingle(EdgeId edgeId, const Edge &edge, const EdgeData &data,
                         const EdgeBackStore &originalSource, RawGraph &graph) {
  auto cookie = std::get_if<PathCookie>(&data.mCtrl.m_details);
  if (!cookie) {
    replaceWithFallback(edgeId, graph);
    return FL_ERROR;
  }

  auto originalSegment =
      originalSource.curveDataAt(cookie->m_path_id, cookie->m_curve_index);
  if (!originalSegment) {
    replaceWithFallback(edgeId, graph);
    return FL_ERROR;
  }

  auto fromNode = graph.nodeById(edge.mFrom);
  auto toNode = graph.nodeById(edge.mTo);

  auto timeRange = originalSegment
                       ? originalSegment->timeRangeAt(cookie->m_split_index,
                                                      cookie->m_time_range)
                       : std::optional<TimeRange>{};

  if (!fromNode || !toNode || !timeRange) {
    FL_ASSERT(false);
    replaceWithFallback(edgeId, graph);
    return FL_ERROR;
  }

  Curve newCurve =
      originalSegment->mCurve.split_between(timeRange->t0, timeRange->t1);
  if (cookie->m_reverse) {
    newCurve = newCurve.reversed();
  }

  return replaceWith(edgeId, newCurve.curveControl(), graph);
}

static RawGraph simpleReplaceAll(const RawGraph &g,
                                 const EdgeBackStore &originalSource) {
  RawGraph result = g;

  for (size_t edgeId = 0; edgeId < result.mEdges.size(); ++edgeId) {
    const auto &edge = result.edgeById(edgeId);
    if (!edge) {
      continue;
    }

    const auto &edgeData = result.edgeDataById(edgeId);

    if (edgeData.mCtrl.m_cmd == CurveCmd::COOKIE) {
      replaceSingle(edgeId, edge, edgeData, originalSource, result);
    }
  }
  return result;
}

inline void addFallback(const RawGraph &graph, const Edge &edge, CurveCtrl ctrl,
                        RawGraph &result) {
  const auto &n1 = graph.nodeById(edge.mFrom);
  const auto &n2 = graph.nodeById(edge.mTo);
  auto newN1 = result.addNode(n1.pt());
  auto newN2 = result.addNode(n2.pt());
  result.addEdge(newN1, newN2, std::move(ctrl));
}

/// Return cookied edge if valid, otherwise add it to the intermediateGraph and
/// return null.
///
/// Expected to not be visdited.
inline CookiedEdge2 prepCookiedEdgeOrAddToGraph(const RawGraph &graph,
                                                const EdgeBackStore &cache,
                                                EdgeId edgeId, const Edge &edge,
                                                RawGraph &result) {
  const auto &edgeData = graph.edgeDataById(edgeId);

  if (edgeData.mCtrl.m_cmd != CurveCmd::COOKIE) {
    addFallback(graph, edge, edgeData.mCtrl, result);
    return {};
  }

  auto cookie = std::get_if<PathCookie>(&edgeData.mCtrl.m_details);
  if (!cookie) {
    FL_ASSERT(false);
    addFallback(graph, edge, CurveCtrl::make_line(), result);
    return {};
  }

  auto originalSegment =
      cache.curveDataAt(cookie->m_path_id, cookie->m_curve_index);
  if (!originalSegment) {
    FL_ASSERT(false);
    addFallback(graph, edge, CurveCtrl::make_line(), result);
    return {};
  }

  return CookiedEdge2{edgeId, &edge, &edgeData, cookie, originalSegment};
}

static MatchInfo simpleForward(const ChainLink &cA, const Bezier3 &bezA,
                               const Bezier3 &candB, double candT) {
  {
    auto tanA = bezA.tangent_end();
    auto tanB = candB.tangent_start();
    auto dA = std::atan2(tanA.y, tanA.x);
    auto dB = std::atan2(tanB.y, tanB.x);
    if (!epsilon_equals(dA, dB, FL_EPSILON * FL_PI2)) {
      return MatchInfo::different();
    }
  }

  const auto &origBez =
      std::get<Bezier3>(cA.mTrackingEdge.mOriginalSegment->mCurve.data());

  auto t = origBez.closestForwardT(candB.pn(), candT);

  if ((t > cA.mChunk->mTr.t0 - FL_EPSILON) && (t <= 1.0 + FL_EPSILON)) {
    auto tanA = origBez.derivative_at(t);
    auto tanB = candB.tangent_end();
    auto dA = std::atan2(tanA.y, tanA.x);
    auto dB = std::atan2(tanB.y, tanB.x);
    if (!epsilon_equals(dA, dB, FL_EPSILON * FL_PI2)) {
      return MatchInfo::different();
    }

    if (t < cA.mChunk->mTr.t0) {
      t = cA.mChunk->mTr.t0;
    }
    if (t > 1.0) {
      t = 1.0;
    }
    return MatchInfo::match(t);
  }

  return MatchInfo::different();
}

// precondition -- curves share one point ?
[[maybe_unused]] static MatchInfo calculateMatch(const ChainLink &linkA,
                                                 const ChainLink &linkB) {
  if (linkA.mTrackingEdge.mOriginalSegment->mCurve.data().index() !=
      linkB.mTrackingEdge.mOriginalSegment->mCurve.data().index()) {
    return MatchInfo::different();
  }

  if (!std::holds_alternative<Bezier3>(
          linkA.mTrackingEdge.mOriginalSegment->mCurve.data())) {
    return MatchInfo::different();
  }

  auto timeRangeA = linkA.originalSegment()->timeRangeAt(
      linkA.cookie()->m_split_index, linkA.cookie()->m_time_range);

  auto timeRangeB = linkB.originalSegment()->timeRangeAt(
      linkB.cookie()->m_split_index, linkB.cookie()->m_time_range);

  if (!timeRangeA || !timeRangeB) {
    return MatchInfo::different();
  }

  linkA.mChunk = ChainLink::Chunk{*timeRangeA,
                                  linkA.originalSegment()->mCurve.split_between(
                                      timeRangeA->t0, timeRangeA->t1)};
  linkB.mChunk = ChainLink::Chunk{*timeRangeB,
                                  linkB.originalSegment()->mCurve.split_between(
                                      timeRangeB->t0, timeRangeB->t1)};

  const auto &locCA = std::get<Bezier3>(linkA.mChunk->mCurveSegment.data());
  const auto &locCB = std::get<Bezier3>(linkB.mChunk->mCurveSegment.data());

  if (epsilon_equals(locCA.pn(), locCB.p0())) {
    return simpleForward(linkA, locCA, locCB, linkB.mChunk->mTr.t1);
  } else if (epsilon_equals(locCA.pn(), locCB.pn())) {
    auto revCB = locCB.reversed();

    auto res = simpleForward(linkA, locCA, revCB, 1.0 - linkB.mChunk->mTr.t0);
    if (res.mLvl != CurveComp::e_DIFFERENT) {
      res.mLvl = CurveComp::e_REVERSE;
    }
    return res;
  }

  return MatchInfo::different();
}

static bool areTriviallyContiguous(const CookiedEdge2 &frontLink,
                                   const CookiedEdge2 &backLink) {
  // Assumption 1: if segments with the same original path and segment are
  // in chain, they can be merged
  // Assumption 2: reversals can't happen without at least a T junction,
  // which can't end up in a chain
  // Assumption 3: self-intersections will always result in separate
  // chains
  return frontLink.mCookie->m_path_id == backLink.mCookie->m_path_id &&
         frontLink.mCookie->m_curve_index == backLink.mCookie->m_curve_index;
}

// TODO Replace with a maybeMerge method
[[maybe_unused]] static CurveComp areContiguous(const CookiedEdge2 &frontLink,
                                                const CookiedEdge2 &backLink) {
  // TODO -- maybe see if curve or reverse are partially the same?

  // Check for obvious sequence (same path and curve ids)
  if (areTriviallyContiguous(frontLink, backLink)) {
    return CurveComp::e_SAME;
  }
  const auto &curveA = frontLink.mOriginalSegment->mCurve;
  const auto &curveB = backLink.mOriginalSegment->mCurve;

  // If curves A and B are the same or B is the reverse of A
  //
  // Assumption: Same as before, if they are the same curve and they
  // connect...we assume that they can be merged. Merging MAY require
  // flipping
  return curveA.isSameOrReverse(curveB);
}

bool maybeMergeFront(const ChainLink &link, Chain &chain) {
  if (areContiguous(link.mTrackingEdge, chain.mStart.mTrackingEdge) >
      CurveComp::e_DIFFERENT) {
    if (!chain.mEnd) {
      chain.mEnd = chain.mStart;
    }
    chain.mStart = link;
    return true;
  }

  // TODO // Test partial match
  // auto res = calculateMatch(link, chain.mStart);
  // if (res.mLvl != CurveComp::e_DIFFERENT) {
  // }

  return false;
}

bool maybeMergeBack(const ChainLink &link, Chain &chain) {
  const auto &endLink = chain.mEnd ? chain.mEnd : chain.mStart;
  if (areContiguous(endLink.mTrackingEdge, link.mTrackingEdge) >
      CurveComp::e_DIFFERENT) {
    chain.mEnd = link;
    return true;
  }

  // TODO // Test partial match
  // auto res = calculateMatch(endLink, link);
  // if (res.mLvl != CurveComp::e_DIFFERENT) {
  //   std::cout << "MATCH" << std::endl;
  // }

  return false;
}

// [[maybe_unused]] static CurveComp maybeMergeBack(const CookiedEdge2
// &frontLink,
//                                                  const CookiedEdge2
//                                                  &backLink, Chain &chain) {
//   auto baseComp = areContiguous(frontLink, backLink);
//   if (baseComp == CurveComp::e_SAME) {
//     // TODO - trivial stitch
//     // update chain's T1 to backLink t
//     return {};
//   } else if (baseComp == CurveComp::e_REVERSE) {
//     // TODO - trivial stitch
//     // update chain's T1 to reversed and updated backlink T value
//     return {};
//   }
//
//   // TODO - try partial compare
//   return baseComp;
// }
//
// [[maybe_unused]] static CurveComp maybeMergeFront(const CookiedEdge2
// &frontLink,
//                                                   const CookiedEdge2
//                                                   &backLink, Chain &chain) {
//   auto baseComp = areContiguous(frontLink, backLink);
//   if (baseComp == CurveComp::e_SAME) {
//     // TODO - trivial stitch
//     // update chain's T0 to frontLink t
//     return {};
//   } else if (baseComp == CurveComp::e_REVERSE) {
//     // TODO - trivial stitch
//     // update chain's T0 to reversed and updated frontlink T value
//     return {};
//   }
//
//   // TODO - try partial compare
//   return baseComp;
// }

static void pushEdge(const RawGraph &graph, NodeId from, NodeId to,
                     const CurveCtrl &newCtrl, RawGraph &result,
                     std::vector<NodeId> &nodeMap) {
  auto newN1 = nodeMap[from];
  auto newN2 = nodeMap[to];
  if (newN1 < 0) {
    const auto &fromNode = graph.nodeById(from);
    newN1 = result.addNode(fromNode.pt());
    nodeMap[from] = newN1;
  }
  if (newN2 < 0) {
    const auto &toNode = graph.nodeById(to);
    newN2 = result.addNode(toNode.pt());
    nodeMap[to] = newN2;
  }
  result.addEdge(newN1, newN2, newCtrl);
}

static void replaceSingle(const RawGraph &graph, CookiedEdge2 edgeAndOrig,
                          RawGraph &result, std::vector<NodeId> &nodeMap) {
  Curve newCurve;

  const auto &edge = *edgeAndOrig.mEdge;
  auto segmentData = edgeAndOrig.mOriginalSegment;
  auto cookie = edgeAndOrig.mCookie;

  const auto &fromNode = graph.nodeById(edge.mFrom);
  const auto &toNode = graph.nodeById(edge.mTo);

  auto timeRange = segmentData ? segmentData->timeRangeAt(cookie->m_split_index,
                                                          cookie->m_time_range)
                               : std::optional<TimeRange>{};

  if (!timeRange || !fromNode || !toNode) {
    FL_ASSERT(true);
    newCurve = Curve::make_line(fromNode.pt(), toNode.pt());
  } else {
    newCurve = segmentData->mCurve.split_between(timeRange->t0, timeRange->t1);
    if (cookie->m_reverse) {
      newCurve = newCurve.reversed();
    }
  }

  pushEdge(graph, edge.mFrom, edge.mTo, newCurve.curveControl(), result,
           nodeMap);
}

static void replaceChain(const RawGraph &graph, const Chain &chain,
                         RawGraph &result, std::vector<NodeId> &nodeMap) {
  const auto &linkA = chain.mStart.mTrackingEdge;
  const auto &linkB = chain.mEnd.mTrackingEdge;

  auto segmentA = linkA.mOriginalSegment;
  auto segmentB = linkB.mOriginalSegment;
  const auto &edgeA = *linkA.mEdge;
  const auto &edgeB = *linkB.mEdge;
  auto cookieA = linkA.mCookie;
  auto cookieB = linkB.mCookie;

  const auto &fromNode = graph.nodeById(edgeA.mFrom);
  const auto &toNode = graph.nodeById(edgeB.mTo);

  auto timeRangeA =
      segmentA->timeRangeAt(cookieA->m_split_index, cookieA->m_time_range);

  auto timeRangeB =
      segmentB->timeRangeAt(cookieB->m_split_index, cookieB->m_time_range);

  if (!segmentA || !segmentB || !timeRangeA || !timeRangeB) {
    pushEdge(graph, fromNode, toNode, CurveCtrl::make_line(), result, nodeMap);
    return;
  }

  {
    auto curve =
        cookieA->m_reverse ? segmentA->mCurve.reversed() : segmentA->mCurve;

    double t0 = cookieA->m_reverse ? 1.0 - timeRangeA->t1 : timeRangeA->t0;
    double t1 = cookieB->m_reverse ? 1.0 - timeRangeB->t0 : timeRangeB->t1;

    if (t0 > 0.0 || t1 < 1.0) {
      curve = curve.split_between(t0, t1);
    }

    pushEdge(graph, edgeA.mFrom, edgeB.mTo, curve.curveControl(), result,
             nodeMap);
  }
}

static RawGraph reconstructCookies(const RawGraph &g,
                                   const AdjacencyLists &adjacencyList,
                                   const EdgeBackStore &cache) {
  RawGraph result;

  // if we don't want a linked list, we can just have incoming and outgoing
  // vectors that we push back to, then we reverse the incoming and combine them
  std::vector<Chain> chains;

  auto visited = std::vector<bool>(g.mEdges.size(), false);

  auto toConvert = std::vector<ChainLink>(g.mEdges.size());

  auto getLink = [&g, &cache, &result, &toConvert](
                     EdgeId edgeId, const Edge &edge) -> const ChainLink & {
    if (!toConvert[edgeId].mTrackingEdge) {
      toConvert[edgeId].mTrackingEdge =
          prepCookiedEdgeOrAddToGraph(g, cache, edgeId, edge, result);
    }
    return toConvert[edgeId];
  };

  {
    for (size_t edgeId = 0; edgeId < g.mEdges.size(); ++edgeId) {
      const auto &edge = g.edgeById(int(edgeId));
      if (visited[edgeId]) {
        continue;
      }
      visited[edgeId] = true;
      if (!edge) {
        continue;
      }

      Chain chain;

      if (const auto &cand = getLink(edgeId, edge)) {
        chain.mStart = cand;
      } else {
        continue;
      }

      // add backward edges
      auto incomingEdges = &adjacencyList.incomingEdges(edge.mFrom);
      while (!incomingEdges->empty()) {
        if (incomingEdges->size() > 1) {
          break;
        }
        const auto &incAdj = incomingEdges->front();

        if (visited[incAdj.mEdgeId]) {
          break;
        }

        const auto &incEdge = g.edgeById(incAdj.mEdgeId);
        if (!incEdge) {
          FL_ASSERT(false);
          break;
        }

        if (const auto &localCEdge = getLink(incAdj.mEdgeId, incEdge)) {
          if (maybeMergeFront(localCEdge, chain)) {
            visited[incAdj.mEdgeId] = true;
          } else {
            // If not contiguous, this is still a candidate for a different
            // chain A bit inefficient that we create the cookied edge
            // regarless, but oh well.
            break;
          }
        } else {
          visited[incAdj.mEdgeId] = true;
          break;
        }

        incomingEdges = &adjacencyList.incomingEdges(incEdge.mFrom);
      }

      // add forward nodes
      auto outgoingEdges = &adjacencyList.outgoingEdges(edge.mTo);
      while (!outgoingEdges->empty()) {
        if (outgoingEdges->size() > 1) {
          break;
        }
        const auto &outAdj = outgoingEdges->front();

        if (visited[outAdj.mEdgeId]) {
          break;
        }

        const auto &outEdge = g.edgeById(outAdj.mEdgeId);
        if (!outEdge) {
          FL_ASSERT(false);
          break;
        }
        if (const auto &localCEdge = getLink(outAdj.mEdgeId, outEdge)) {
          if (maybeMergeBack(localCEdge, chain)) {
            visited[outAdj.mEdgeId] = true;
          } else {
            // If not contiguous, this is still a candidate for a different
            // chain A bit inefficient that we create the cookied edge
            // regarless, but oh well.
            break;
          }
        } else {
          visited[outAdj.mEdgeId] = true;
          break;
        }

        outgoingEdges = &adjacencyList.outgoingEdges(outEdge.mTo);
      }

      chains.push_back(chain);
    }
  }

  {
    std::vector<NodeId> nodeMap(g.mNodes.size(), -1);
    for (const auto &ch : chains) {
      if (ch.size() == 1) {
        replaceSingle(g, ch.mStart.mTrackingEdge, result, nodeMap);
      } else if (ch.size() > 1) {
        replaceChain(g, ch, result, nodeMap);
      }
    }
  }

  return result;
}

}  // namespace priv

RawGraph PathGraphCookieUtil::replaceCookies(
    const PathGraph &g, const EdgeBackStore &originalSource,
    bool stitchSegments) {
  if (!stitchSegments) {
    return priv::simpleReplaceAll(g.rawGraph(), originalSource);
  }

  return priv::reconstructCookies(g.rawGraph(), g.adjacencyLists(),
                                  originalSource);
}

}  // namespace flbool
