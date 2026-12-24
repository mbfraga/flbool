// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#include "fl_path_graph.h"

#include <algorithm>
#include <cmath>
#include <optional>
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
} // namespace priv

PathGraph::PathGraph(RawGraph &&coreData) : mStorage{std::move(coreData)} {
  regenerateAdjacencyLists();
}

size_t PathGraph::numberOfEdges() const {
  return std::count_if(mStorage.mEdges.begin(), mStorage.mEdges.end(),
                       [](const Edge &edge) { return edge.active(); });
}

std::vector<EdgeId> PathGraph::edgesBetweenNodes(NodeId fromNodeId,
                                                 NodeId toNodeId) const {
  if (!mStorage.nodeById(fromNodeId) || !mStorage.nodeById(toNodeId)) {
    return {};
  }

  std::vector<EdgeId> result;
  for (const auto &adj : mAdjacencyLists.incomingEdges(fromNodeId)) {
    if (auto edge = edgeById(adj.mEdgeId); edge && edge.mFrom == toNodeId) {
      result.push_back(adj.mEdgeId);
    }
  }
  for (const auto &adj : mAdjacencyLists.outgoingEdges(fromNodeId)) {
    if (auto edge = edgeById(adj.mEdgeId); edge && edge.mTo == toNodeId) {
      result.push_back(adj.mEdgeId);
    }
  }

  return result;
}

NodeId PathGraph::addNode(Point pt) {
  auto res = mStorage.add_node(pt);
  if (res >= 0) {
    mAdjacencyLists.pushList();
  }
  return res;
}

int PathGraph::removeNode(NodeId nodeId) {
  if (!mStorage.mayHaveNode(nodeId) || !mAdjacencyLists.hasList(nodeId)) {
    return FL_MISS;
  }

  // Remove node and its adjacency list -- we do this first because we take
  // advantage of soft deletion, and to save some work from deleting connected
  // edges.
  mStorage.mNodes[nodeId].deactivate();

  auto inc = mAdjacencyLists.takeIncomingFor(nodeId);
  auto out = mAdjacencyLists.takeOutgoingFor(nodeId);

  // Remove all connected edges first
  for (const auto &adj : inc) {
    innerRemoveEdge(adj.mEdgeId, nodeId);
  }
  for (const auto &adj : out) {
    innerRemoveEdge(adj.mEdgeId, nodeId);
  }

  return FL_SUCCESS;
}

EdgeId PathGraph::connectNodes(NodeId fromNodeId, NodeId toNodeId,
                               CurveCtrl &&ctrl) {
  if (fromNodeId == toNodeId && (ctrl.is_noop() || ctrl.is_line())) {
    return -1;
  }

  if (!nodeById(fromNodeId) || !nodeById(toNodeId)) {
    return -1;
  }

  if (ctrl.is_line()) {
    for (auto edgeId : edgesBetweenNodes(fromNodeId, toNodeId)) {
      auto edgeData = mStorage.edgeDataById(edgeId);
      if (edgeById(edgeId).active() && edgeData.mCtrl.is_line()) {
        return -1;
      }
    }
  }

  auto newId = mStorage.add_edge(fromNodeId, toNodeId, std::move(ctrl));

  addEdgeToAdjacencyLists(newId, fromNodeId, toNodeId);

  return newId;
}

int PathGraph::removeEdge(EdgeId edgeId) { return innerRemoveEdge(edgeId); }

bool PathGraph::isNodeConnected(NodeId nodeId) const {
  return !mAdjacencyLists.outgoingEdges(nodeId).empty() ||
         !mAdjacencyLists.incomingEdges(nodeId).empty();
}

void PathGraph::write_to_sink(IPathSink &sink) const {
  auto edgePaths = findAllPaths();

  for (const auto &edgePath : edgePaths) {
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
          if (auto c0 = std::get_if<Bezier2::Cmds>(&edgeData.mCtrl.m_details)) {
            sink.quad_to(c0->x, c0->y, toPt.x, toPt.y);
          } else {
            sink.line_to(toPt.x, toPt.y);
          }
          break;
        }
        case CurveCmd::CUBIC: {
          if (auto cmds =
                  std::get_if<Bezier3::Cmds>(&edgeData.mCtrl.m_details)) {
            sink.cubic_to(cmds->m_p0.x, cmds->m_p0.y, cmds->m_p1.x, cmds->m_p1.y,
                         toPt.x, toPt.y);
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
  std::vector<EdgeId> edgeIds;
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

} // namespace

std::vector<PathGraph::EdgePath> PathGraph::findAllPaths() const {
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

  // Iterate through edges and try to find contiguous segments between junctions
  for (size_t i = 0; i < mStorage.mEdges.size(); ++i) {
    if (visitedEdges[i] || !edgeById(i).active()) {
      continue;
    }

    // Trace forward from the current edge
    std::vector<EdgeId> forwardPath;
    NodeId currentNodeId = edgeById(i).mTo;
    EdgeId currentEdgeId = i;
    visitedEdges[i] = true;
    forwardPath.push_back(currentEdgeId);

    while (nodeDegrees[currentNodeId] == 2) {
      const auto &outgoing = mAdjacencyLists.outgoingEdges(currentNodeId);
      // At a degree-2 node, there's one incoming and one outgoing edge.
      // Find the one that isn't the reverse of the one we came in on.
      // This is a simple but effective way to find the continuation.
      const Edge &prevEdge = edgeById(currentEdgeId);
      EdgeId nextEdgeId = -1;
      for (const auto &adj : outgoing) {
        if (edgeById(adj.mEdgeId).mTo != prevEdge.mFrom) {
          nextEdgeId = adj.mEdgeId;
          break;
        }
      }
      if (nextEdgeId == -1 || visitedEdges[nextEdgeId]) {
        // eh, I think this can happen? a degree-2 node could be composed of two
        // incoming nodes
        break; // Should not happen in well-formed degree-2 node
      }

      visitedEdges[nextEdgeId] = true;
      forwardPath.push_back(nextEdgeId);
      currentEdgeId = nextEdgeId;
      currentNodeId = edgeById(currentEdgeId).mTo;
    }

    NodeId endNode = currentNodeId;

    // Trace backward from the current edge
    std::vector<EdgeId> backwardPath;
    currentNodeId = edgeById(i).mFrom;
    currentEdgeId = i;

    while (nodeDegrees[currentNodeId] == 2) {
      const auto &incoming = mAdjacencyLists.incomingEdges(currentNodeId);
      const Edge &prevEdge = edgeById(currentEdgeId);
      EdgeId nextEdgeId = -1;
      for (const auto &adj : incoming) {
        if (edgeById(adj.mEdgeId).mFrom != prevEdge.mTo) {
          nextEdgeId = adj.mEdgeId;
          break;
        }
      }
      if (nextEdgeId == -1 || visitedEdges[nextEdgeId]) {
        break;
      }

      visitedEdges[nextEdgeId] = true;
      backwardPath.push_back(nextEdgeId);
      currentEdgeId = nextEdgeId;
      currentNodeId = edgeById(currentEdgeId).mFrom;
    }
    NodeId startNode = currentNodeId;

    // Combine the paths
    DecomposedSegment seg;
    seg.startNode = startNode;
    seg.endNode = endNode;
    std::reverse(backwardPath.begin(), backwardPath.end());
    seg.edgeIds.insert(seg.edgeIds.end(), backwardPath.begin(),
                       backwardPath.end());
    seg.edgeIds.insert(seg.edgeIds.end(), forwardPath.begin(),
                       forwardPath.end());
    seg.isClosed = (startNode == endNode);
    segments.push_back(std::move(seg));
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
  for (size_t first = 0, last = 0; first < endpoints.size(); first = last) {
    std::vector<SegmentEndpoint> arrivals, departures;
    for (; last < endpoints.size() &&
           endpoints[last].nodeId == endpoints[first].nodeId;
         ++last) {
      const auto &ep = endpoints[last];
      (ep.isDeparture ? departures : arrivals).push_back(ep);
    }

    std::vector<bool> departuresUsed(departures.size(), false);
    for (const auto &in_ep : arrivals) {
      double best_ccw_angle = 1e9; // Initialize with a large value
      int best_match_idx = -1;

      for (size_t i = 0; i < departures.size(); ++i) {
        if (departuresUsed[i]) {
          continue;
        }
        const auto &out_ep = departures[i];

        // Calculate the angle difference in a counter-clockwise direction.
        double ccw_diff = out_ep.angle - in_ep.angle;

        // If the difference is negative, add 2*PI to wrap it around
        // into a positive value (e.g., going from 350deg to 10deg).
        if (ccw_diff < 0) {
          ccw_diff += FL_PI2;
        }

        // We are looking for the smallest positive angle, which corresponds
        // to the first available departure in the CCW direction.
        if (ccw_diff < best_ccw_angle) {
          best_ccw_angle = ccw_diff;
          best_match_idx = int(i);
        }
      }

      // We pair with the best match found.
      // The angle tolerance check here would act as a maximum 'turn' angle.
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
  std::vector<EdgePath> finalPaths;
  std::vector<bool> segmentBuilt(segments.size(), false);

  for (size_t i = 0; i < segments.size(); ++i) {
    if (segmentBuilt[i]) {
      continue;
    }
    segmentBuilt[i] = true;

    // Trace backward to find the start of the full path
    std::vector<size_t> chain{i};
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

    EdgePath path;
    for (const auto index : chain) {
      const auto &edgeIds = segments[index].edgeIds;
      path.mEdgeIds.insert(path.mEdgeIds.end(), edgeIds.begin(), edgeIds.end());
    }

    // Otherwise, tracing forward only stops early if it is back at the start
    path.mIsClosed = segments[i].isClosed || next >= 0;
    finalPaths.push_back(std::move(path));
  }

  return finalPaths;
}

int PathGraph::innerRemoveEdge(EdgeId edgeId, NodeId originId) {
  if (!mStorage.mayHaveEdge(edgeId)) {
    return FL_MISS;
  }

  // Copy, since deactivating the edge resets its nodes
  const auto edge = mStorage.mEdges[edgeId];

  removeEdgeFromAdjacencyLists(edgeId, edge.mFrom, edge.mTo);
  mStorage.mEdges[edgeId].deactivate();

  if (edge.mFrom != originId && !isNodeConnected(edge.mFrom)) {
    removeNode(edge.mFrom);
  }
  if (edge.mTo != originId && !isNodeConnected(edge.mTo)) {
    removeNode(edge.mTo);
  }

  return FL_SUCCESS;
}

void PathGraph::addEdgeToAdjacencyLists(EdgeId edgeId, NodeId fromNodeId,
                                        NodeId toNodeId) {
  if (!mAdjacencyLists.hasList(fromNodeId) || !mAdjacencyLists.hasList(toNodeId)) {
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

void PathGraph::removeEdgeFromAdjacencyLists(EdgeId edgeId, NodeId fromNodeId,
                                             NodeId toNodeId) {
  if (mAdjacencyLists.hasList(fromNodeId)) {
    auto &outgoing = mAdjacencyLists.mOutgoingEdges[fromNodeId];
    outgoing.erase(std::remove_if(outgoing.begin(), outgoing.end(),
                                  [edgeId](const Adjacency &adj) {
                                    return adj.mEdgeId == edgeId;
                                  }),
                   outgoing.end());
  }

  if (mAdjacencyLists.hasList(toNodeId)) {
    auto &incoming = mAdjacencyLists.mIncomingEdges[toNodeId];
    incoming.erase(std::remove_if(incoming.begin(), incoming.end(),
                                  [edgeId](const Adjacency &adj) {
                                    return adj.mEdgeId == edgeId;
                                  }),
                   incoming.end());
  }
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

} // namespace flbool
