// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#include "fl_path_graph.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <span>
#include <utility>
#include <variant>

namespace flbool {

namespace priv {

static std::optional<std::pair<double, double>>
calculateAngles(const PathGraph &g, EdgeId edgeId, Edge edge) {
  const auto &edgeData = g.rawGraph().edgeDataById(edgeId);
  const auto &n1 = g.nodeById(edge.mFrom);
  const auto &n2 = g.nodeById(edge.mTo);

  if (!n1 || !n2) {
    FL_ASSERT(false);
    return {};
  }

  // Note: nodes are rounded to the snap rounding grid, but control points are
  // not. So if a control point is within a few pixels of its node, the angle
  // may be mostly rounding error. That rarely matters for how edges are paired,
  // and never for the region, so it is not worth passing the pixel size here.
  double startAngle = std::atan2(n2.mPt.y - n1.mPt.y, n2.mPt.x - n1.mPt.x);
  double endAngle = startAngle;

  if (edgeData.mCtrl.is_quad()) {
    if (auto cmd = std::get_if<Bezier2::Cmds>(&edgeData.mCtrl.m_details)) {
      Bezier2 c{n1.pt(), *cmd, n2.pt()};
      auto tan0 = c.tangent_start();
      auto tan1 = c.tangent_end();
      startAngle = std::atan2(tan0.y, tan0.x);
      endAngle = std::atan2(tan1.y, tan1.x);
    }
  } else if (edgeData.mCtrl.is_cubic()) {
    if (auto cmd = std::get_if<Bezier3::Cmds>(&edgeData.mCtrl.m_details)) {
      Bezier3 c{n1.pt(), cmd->m_p0, cmd->m_p1, n2.pt()};
      auto tan0 = c.tangent_start();
      auto tan1 = c.tangent_end();
      startAngle = std::atan2(tan0.y, tan0.x);
      endAngle = std::atan2(tan1.y, tan1.x);
    }
  }

  return std::make_pair(startAngle, endAngle);
}
}  // namespace priv

PathGraph::PathGraph(RawGraph &&coreData) : mStorage{std::move(coreData)} {
  regenerateAdjacencyLists();
}

NodeId PathGraph::addNode(Point pt) {
  auto res = mStorage.add_node(pt);
  if (res >= 0) {
    mAdjacencyLists.pushList();
  }
  return res;
}

EdgeId PathGraph::connectNodes(NodeId fromNodeId,
                               NodeId toNodeId,
                               CurveCtrl &&ctrl) {
  if (fromNodeId == toNodeId && (ctrl.is_noop() || ctrl.is_line())) {
    return -1;
  }

  if (!nodeById(fromNodeId) || !nodeById(toNodeId)) {
    return -1;
  }

  auto newId = mStorage.add_edge(fromNodeId, toNodeId, std::move(ctrl));

  addEdgeToAdjacencyLists(newId, fromNodeId, toNodeId);

  return newId;
}

void PathGraph::write_to_sink(IPathSink &sink) const {
  const auto edgePaths = findAllPaths();

  for (const auto &edgePath : edgePaths.mPaths) {
    bool firstEdge = true;

    for (auto e : edgePath.mEdgeIds) {
      if (const auto &edge = edgeById(e)) {
        const auto &edgeData = edgeDataById(e);
        if (firstEdge) {
          auto startNode = nodeById(edge.mFrom);
          auto startPt = startNode.pt();
          sink.move_to(startPt.x, startPt.y);
          firstEdge = false;
        }

        auto to = nodeById(edge.mTo);
        auto toPt = to.pt();

        switch (edgeData.mCtrl.type()) {
          case CurveCmd::LINE: {
            sink.line_to(toPt.x, toPt.y);
            break;
          }
          case CurveCmd::QUAD: {
            if (auto c0 =
                    std::get_if<Bezier2::Cmds>(&edgeData.mCtrl.m_details)) {
              sink.quad_to(c0->x, c0->y, toPt.x, toPt.y);
            } else {
              sink.line_to(toPt.x, toPt.y);
            }
            break;
          }
          case CurveCmd::CUBIC: {
            if (auto cmds =
                    std::get_if<Bezier3::Cmds>(&edgeData.mCtrl.m_details)) {
              sink.cubic_to(cmds->m_p0.x, cmds->m_p0.y, cmds->m_p1.x,
                            cmds->m_p1.y, toPt.x, toPt.y);
            } else {
              sink.line_to(toPt.x, toPt.y);
            }
            break;
          }
          case CurveCmd::COOKIE: {
            // remove -- only for debug
            sink.line_to(toPt.x, toPt.y);
            break;
          }
          default: {
            break;
          }
        }
      }
    }

    if (edgePath.mIsClosed) {
      sink.close();
    }
  }
}

namespace {

/// Path of edges without branches, in the direction of the edges
struct DecomposedSegment {
  std::span<const EdgeId> edgeIds;
  NodeId startNode;
  NodeId endNode;
  bool isClosed = false;
};

/// End of a segment at a junction
struct SegmentEndpoint {
  NodeId nodeId;     ///< The junction
  size_t segment;    ///< Index into the segments
  bool isDeparture;  ///< Whether the segment starts here, or ends
  double angle;      ///< Tangent of the segment at the junction
};

double angleOf(const std::vector<Adjacency> &adjacencies, EdgeId edgeId) {
  const auto it =
      std::find_if(adjacencies.begin(), adjacencies.end(),
                   [edgeId](const auto &adj) { return adj.mEdgeId == edgeId; });
  FL_ASSERT(it != adjacencies.end());
  return it != adjacencies.end() ? it->mAngle : 0.0;
}

}  // namespace

PathGraph::EdgePaths PathGraph::findAllPaths() const {
  std::vector<bool> visitedEdges(mStorage.mEdges.size(), false);

  // === PHASE 1: PRE-COMPUTATION - CALCULATE NODE DEGREES ===
  std::vector<int> nodeDegrees(mStorage.mNodes.size(), 0);
  for (const auto &edge : mStorage.mEdges) {
    if (edge) {
      nodeDegrees[edge.mFrom]++;
      nodeDegrees[edge.mTo]++;
    }
  }

  std::vector<DecomposedSegment> segments;
  std::vector<EdgeId> segmentEdges;  // Of all segments, one after the other
  segmentEdges.reserve(mStorage.mEdges.size());  // They need it to stay there

  // Iterate through edges and try to find contiguous segments between junctions
  for (size_t i = 0; i < mStorage.mEdges.size(); ++i) {
    if (visitedEdges[i] || !edgeById(i).active()) {
      continue;
    }

    // Trace forward from the current edge
    const size_t start = segmentEdges.size();
    NodeId currentNodeId = edgeById(i).mTo;
    EdgeId currentEdgeId = i;
    visitedEdges[i] = true;
    segmentEdges.push_back(currentEdgeId);

    while (nodeDegrees[currentNodeId] == 2) {
      const auto &outgoing = mAdjacencyLists.outgoingEdges(currentNodeId);
      // With one edge in and one out, the only way is on. That may lead right
      // back to where the last edge started, if a figure has two edges.
      if (outgoing.empty()) {
        break;  // Two incoming edges, which well-formed graphs do not have
      }
      const EdgeId nextEdgeId = outgoing.front().mEdgeId;
      if (visitedEdges[nextEdgeId]) {
        break;  // Back at the first edge
      }

      visitedEdges[nextEdgeId] = true;
      segmentEdges.push_back(nextEdgeId);
      currentEdgeId = nextEdgeId;
      currentNodeId = edgeById(currentEdgeId).mTo;
    }

    NodeId endNode = currentNodeId;

    // Trace backward from the current edge
    const size_t backwardStart = segmentEdges.size();
    currentNodeId = edgeById(i).mFrom;
    currentEdgeId = i;

    while (nodeDegrees[currentNodeId] == 2) {
      const auto &incoming = mAdjacencyLists.incomingEdges(currentNodeId);
      if (incoming.empty()) {
        break;
      }
      const EdgeId nextEdgeId = incoming.front().mEdgeId;
      if (visitedEdges[nextEdgeId]) {
        break;
      }

      visitedEdges[nextEdgeId] = true;
      segmentEdges.push_back(nextEdgeId);
      currentEdgeId = nextEdgeId;
      currentNodeId = edgeById(currentEdgeId).mFrom;
    }
    NodeId startNode = currentNodeId;

    // Move the edges before the current one to the front, in their direction
    const auto edgeIds = std::span(segmentEdges).subspan(start);
    const auto backward = edgeIds.subspan(backwardStart - start);
    std::ranges::reverse(backward);
    std::ranges::rotate(edgeIds, backward.begin());

    segments.push_back({edgeIds, startNode, endNode, startNode == endNode});
  }

  // Collect the segment endpoints at junction nodes. Grouped by junction, these
  // can then be used to test stitching segments across them
  std::vector<SegmentEndpoint> endpoints;
  for (size_t i = 0; i < segments.size(); ++i) {
    const auto &seg = segments[i];
    if (seg.isClosed) {
      continue;
    }
    endpoints.push_back({seg.startNode, i, true,
                         angleOf(mAdjacencyLists.outgoingEdges(seg.startNode),
                                 seg.edgeIds.front())});
    endpoints.push_back({seg.endNode, i, false,
                         angleOf(mAdjacencyLists.incomingEdges(seg.endNode),
                                 seg.edgeIds.back())});
  }

  std::sort(endpoints.begin(), endpoints.end(),
            [](const SegmentEndpoint &a, const SegmentEndpoint &b) {
              return a.nodeId != b.nodeId ? a.nodeId < b.nodeId
                                          : a.segment < b.segment;
            });

  // Index of the connected segment for each segment, -1 if there is none
  std::vector<int> forwardConnections(segments.size(), -1);
  std::vector<int> backwardConnections(segments.size(), -1);

  // Find best connections for all junctions
  std::vector<SegmentEndpoint> arrivals, departures;
  std::vector<bool> departuresUsed;
  for (size_t first = 0, last = 0; first < endpoints.size(); first = last) {
    arrivals.clear();
    departures.clear();
    for (; last < endpoints.size() &&
           endpoints[last].nodeId == endpoints[first].nodeId;
         ++last) {
      const auto &ep = endpoints[last];
      (ep.isDeparture ? departures : arrivals).push_back(ep);
    }

    departuresUsed.assign(departures.size(), false);
    for (const auto &in_ep : arrivals) {
      double best_cw_angle = 1e9;  // Initialize with a large value
      int best_match_idx = -1;

      for (size_t i = 0; i < departures.size(); ++i) {
        if (departuresUsed[i]) {
          continue;
        }
        const auto &out_ep = departures[i];

        // Clockwise angle from the way back along the arrival. The smallest one
        // is the sharpest turn to the left (with y up), onto the edge right
        // next to the arrival. There is nothing in between, so figures can not
        // cross.
        double cw_diff = in_ep.angle + FL_PI - out_ep.angle;
        if (cw_diff < 0) {
          cw_diff += FL_PI2;
        } else if (cw_diff >= FL_PI2) {
          cw_diff -= FL_PI2;
        }

        if (cw_diff < best_cw_angle) {
          best_cw_angle = cw_diff;
          best_match_idx = int(i);
        }
      }

      if (best_match_idx != -1) {
        departuresUsed[best_match_idx] = true;
        forwardConnections[in_ep.segment] =
            int(departures[best_match_idx].segment);
        backwardConnections[departures[best_match_idx].segment] =
            int(in_ep.segment);
      }
    }
  }

  // Finally, assemble the connected segments into final EdgePaths.
  EdgePaths result;
  result.mEdgeIds.reserve(segmentEdges.size());  // The paths refer to it
  std::vector<size_t> chain;
  std::vector<bool> segmentBuilt(segments.size(), false);

  for (size_t i = 0; i < segments.size(); ++i) {
    if (segmentBuilt[i]) {
      continue;
    }
    segmentBuilt[i] = true;

    // Trace backward to find the start of the full path
    chain.assign(1, i);
    for (int prev = backwardConnections[i]; prev >= 0 && !segmentBuilt[prev];
         prev = backwardConnections[prev]) {
      segmentBuilt[prev] = true;
      chain.push_back(size_t(prev));
    }
    std::reverse(chain.begin(), chain.end());

    // Trace forward to find the rest of the path
    int next = forwardConnections[i];
    for (; next >= 0 && !segmentBuilt[next]; next = forwardConnections[next]) {
      segmentBuilt[next] = true;
      chain.push_back(size_t(next));
    }

    const size_t start = result.mEdgeIds.size();
    for (const auto index : chain) {
      const auto edgeIds = segments[index].edgeIds;
      result.mEdgeIds.insert(result.mEdgeIds.end(), edgeIds.begin(),
                             edgeIds.end());
    }

    // Otherwise, tracing forward only stops early if it is back at the start
    result.mPaths.push_back({std::span(result.mEdgeIds).subspan(start),
                             segments[i].isClosed || next >= 0});
  }

  return result;
}

void PathGraph::addEdgeToAdjacencyLists(EdgeId edgeId,
                                        NodeId fromNodeId,
                                        NodeId toNodeId) {
  if (!mAdjacencyLists.hasList(fromNodeId) ||
      !mAdjacencyLists.hasList(toNodeId)) {
    FL_ASSERT(false, "Nodes not in adjacency list");
    return;
  }

  const auto &edge = edgeById(edgeId);
  if (!edge) {
    FL_ASSERT(false, "Edge does not exist");
    return;
  }

  auto angles = priv::calculateAngles(*this, edgeId, edge);
  if (!angles) {
    FL_ASSERT(false);
    return;
  }

  mAdjacencyLists.mOutgoingEdges[fromNodeId].push_back(
      Adjacency{edgeId, angles->first});
  mAdjacencyLists.mIncomingEdges[toNodeId].push_back(
      Adjacency{edgeId, angles->second});
}

void PathGraph::regenerateAdjacencyLists() {
  AdjacencyLists newList;
  newList.mIncomingEdges.resize(mStorage.mNodes.size());
  newList.mOutgoingEdges.resize(mStorage.mNodes.size());
  std::swap(mAdjacencyLists, newList);

  auto edgeId = 0;
  for (const auto &edge : mStorage.mEdges) {
    if (edge) {
      addEdgeToAdjacencyLists(edgeId, edge.mFrom, edge.mTo);
    }
    edgeId++;
  }
}

}  // namespace flbool
