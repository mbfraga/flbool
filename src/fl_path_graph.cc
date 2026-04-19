// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#include "fl_path_graph.h"

#include <algorithm>
#include <map>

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

  if (edgeData.mCtrl.m_cmd == CurveCmd::QUAD) {
    if (auto cmd = std::get_if<Bezier2::Cmds>(&edgeData.mCtrl.m_details)) {
      Bezier2 c{n1.pt(), *cmd, n2.pt()};
      auto tan0 = c.tangent_start();
      auto tan1 = c.tangent_end();
      startAngle = std::atan2(tan0.y, tan0.x);
      endAngle = std::atan2(tan1.y, tan1.x);
    }
  } else if (edgeData.mCtrl.m_cmd == CurveCmd::CUBIC) {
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

bool PathGraph::empty() const {
  // Since we soft delete edges, this may not be true. We can figure that out
  // later
  if (mStorage.mEdges.empty()) {
    return true;
  }
  return !std::any_of(mStorage.mEdges.begin(), mStorage.mEdges.end(),
                      [](const Edge &edge) { return edge.active(); });
}

size_t PathGraph::numberOfEdges() const {
  return std::count_if(mStorage.mEdges.begin(), mStorage.mEdges.end(),
                       [](const Edge &edge) { return edge.active(); });
}

size_t PathGraph::numOfIncomingEdges(NodeId nodeId) const {
  return mAdjacyList.incomingEdges(nodeId).size();
}

size_t PathGraph::numOfOutgoingEdges(NodeId nodeId) const {
  return mAdjacyList.outgoingEdges(nodeId).size();
}

std::vector<EdgeId> PathGraph::edgesBetweenNodes(NodeId fromNodeId,
                                                 NodeId toNodeId) const {
  if (!mStorage.nodeById(fromNodeId) || !mStorage.nodeById(toNodeId)) {
    return {};
  }

  std::vector<EdgeId> result;
  for (const auto &adj : mAdjacyList.incomingEdges(fromNodeId)) {
    if (auto edge = edgeById(adj.mEdgeId); edge && edge.mTo == toNodeId) {
      result.push_back(adj.mEdgeId);
    }
  }
  for (const auto &adj : mAdjacyList.outgoingEdges(fromNodeId)) {
    if (auto edge = edgeById(adj.mEdgeId); edge && edge.mFrom == toNodeId) {
      result.push_back(adj.mEdgeId);
    }
  }

  return result;
}

NodeId PathGraph::addNode(Point pt) {
  auto res = mStorage.addNode(pt);
  if (res >= 0) {
    mAdjacyList.pushList();
  }
  return res;
}

int PathGraph::removeNode(NodeId nodeId) {
  if (!mStorage.mayHaveNode(nodeId) || !mAdjacyList.hasList(nodeId)) {
    return FL_MISS;
  }

  // Remove node and its adjacency list -- we do this first because we take
  // advantage of soft deletion, and to save some work from deleting connected
  // edges.
  mStorage.mNodes[nodeId].deactivate();

  auto inc = mAdjacyList.takeIncomingFor(nodeId);
  auto out = mAdjacyList.takeOutgoingFor(nodeId);

  // Remove all connected edges first
  for (const auto &adj : inc) {
    innerRemoveEdge(adj.mEdgeId, nodeId);
  }
  for (const auto &adj : out) {
    innerRemoveEdge(adj.mEdgeId, nodeId);
  }

  return FL_SUCCESS;
}

int PathGraph::moveNode(NodeId nodeId, Point newPosition) {
  if (!mStorage.mayHaveNode(nodeId) || !mAdjacyList.hasList(nodeId)) {
    return FL_MISS;
  }

  auto &node = mStorage.mNodes[nodeId];

  auto lastPos = node.pt();

  node.mPt = newPosition;

  // Update all connected edge curves
  updateEdgeCurvesForNode(nodeId, lastPos, newPosition);

  return FL_SUCCESS;
}

EdgeId PathGraph::connectNodes(NodeId fromNodeId, NodeId toNodeId,
                               CurveCtrl &&ctrl, bool rectify) {
  if (fromNodeId == toNodeId &&
      (ctrl.m_cmd == CurveCmd::NO_OP || ctrl.m_cmd == CurveCmd::LINE)) {
    return -1;
  }

  const auto *fromNode = &nodeById(fromNodeId);
  const auto *toNode = &nodeById(toNodeId);
  if (!fromNode || !toNode) {
    return -1;
  }

  if (ctrl.m_cmd == CurveCmd::LINE) {
    for (auto edgeId : edgesBetweenNodes(fromNodeId, toNodeId)) {
      auto edgeData = mStorage.edgeDataById(edgeId);
      if (edgeById(edgeId).active() && edgeData.mCtrl.m_cmd == CurveCmd::LINE) {
        return -1;
      }
    }
  }

  // I think this rectification isn't working super well. Should probably also
  // add a regularization method
  if (rectify && numOfIncomingEdges(toNodeId) > 0 &&
      numOfOutgoingEdges(toNodeId) == 0 &&
      numOfOutgoingEdges(fromNodeId) >= 0) {
    if (auto *pts = std::get_if<Bezier3::Cmds>(&ctrl.m_details)) {
      std::swap(pts->m_p0, pts->m_p1);
    }

    // rectify edge to go with current.
    std::swap(fromNodeId, toNodeId);
    std::swap(fromNode, toNode);
  }

  auto newId = mStorage.addEdge(fromNodeId, toNodeId, std::move(ctrl));

  addEdgeToAdjacencyLists(newId, fromNodeId, toNodeId);

  return newId;
}

int PathGraph::removeEdge(EdgeId edgeId) { return innerRemoveEdge(edgeId); }

int PathGraph::replaceEdgeCtrl(EdgeId edgeId, CurveCtrl &&ctrl) {
  if (!mStorage.mayHaveEdge(edgeId)) {
    return FL_MISS;
  }

  mStorage.mEdgeData[edgeId] = {std::move(ctrl)};
  updateAdjacencyAnglesForEdge(edgeId);

  return FL_SUCCESS;
}

bool PathGraph::isNodeConnected(NodeId nodeId) const {
  return !mAdjacyList.outgoingEdges(nodeId).empty() ||
         !mAdjacyList.incomingEdges(nodeId).empty();
}

void PathGraph::forEachNode(
    const std::function<VisitRes(NodeId id, const Node &)> &op) const {
  if (!op) {
    FL_ASSERT(false);
    return;
  }

  for (size_t nodeId = 0; nodeId < mStorage.mNodes.size(); ++nodeId) {
    if (const auto &node = nodeById(nodeId)) {
      op(nodeId, node);
    }
  }
}

std::optional<Curve> PathGraph::curveFor(EdgeId id) const {
  const auto &edge = edgeById(id);
  if (!edge) {
    return std::nullopt;
  }

  const auto &edgeData = mStorage.edgeDataById(id);

  return mStorage.curveFor(edge, edgeData);
}

bool PathGraph::simpleValidate() const {
  if (mStorage.mNodes.size() != mAdjacyList.mIncomingEdges.size() ||
      mStorage.mNodes.size() != mAdjacyList.mOutgoingEdges.size()) {
    return false;
  }

  return mStorage.mEdges.size() == mStorage.mEdgeData.size();
}

void PathGraph::write_to_sink(IPathSink &sink) {
  auto edgePaths = findAllPaths();

  for (const auto &edgePath : edgePaths) {
    bool firstEdge = true;

    for (auto e : edgePath.mEdgeIds) {
      if (const auto &edge = edgeById(e)) {
        const auto &edgeData = edgeDataById(e);
        if (firstEdge) {
          auto startNode = nodeById(edge.mFrom);
          auto startPt = startNode.pt();
          sink.moveTo(startPt.x, startPt.y);
          firstEdge = false;
        }

        auto to = nodeById(edge.mTo);
        auto toPt = to.pt();

        switch (edgeData.mCtrl.m_cmd) {
        case CurveCmd::LINE: {
          sink.lineTo(toPt.x, toPt.y);
          break;
        }
        case CurveCmd::QUAD: {
          if (auto c0 = std::get_if<Bezier2::Cmds>(&edgeData.mCtrl.m_details)) {
            sink.quadTo(c0->x, c0->y, toPt.x, toPt.y);
          } else {
            sink.lineTo(toPt.x, toPt.y);
            break;
          }
        }
        case CurveCmd::CUBIC: {
          if (auto cmds =
                  std::get_if<Bezier3::Cmds>(&edgeData.mCtrl.m_details)) {
            auto c0 = cmds->m_p0;
            auto c1 = cmds->m_p1;
            sink.cubicTo(cmds->m_p0.x, cmds->m_p0.y, cmds->m_p1.x, cmds->m_p1.y,
                         toPt.x, toPt.y);
          } else {
            sink.lineTo(toPt.x, toPt.y);
          }
          break;
        }
        case CurveCmd::COOKIE: {
          // remove -- only for debug
          sink.lineTo(toPt.x, toPt.y);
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

// Represents a simple, unbranching path of edges found during decomposition.
struct DecomposedSegment {
  std::vector<EdgeId> edgeIds;
  NodeId startNode;
  NodeId endNode;
  bool isClosed = false;
};

// Represents an endpoint of a DecomposedSegment at a junction.
struct SegmentEndpoint {
  int segmentIndex; // Index into the main segments vector
  bool isDeparture; // True if the segment "departs" from the junction
  double angle;     // Angle of the edge connecting to the junction
};

struct Junction {
  NodeId mId;
  const std::vector<Adjacency> &mIncoming;
  const std::vector<Adjacency> &mOutgoing;
};

std::vector<PathGraph::EdgePath> PathGraph::findAllPaths() const {
  std::vector<EdgePath> allPaths;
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
      const auto &outgoing = mAdjacyList.outgoingEdges(currentNodeId);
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
      const auto &incoming = mAdjacyList.incomingEdges(currentNodeId);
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
    segments.push_back(seg);
  }

  // Create a map of junction nodes and corresponding segment endpoints
  // This map can then be used to test stitching segments across these junctions
  std::map<NodeId, std::vector<SegmentEndpoint>> junctionMap;
  for (size_t i = 0; i < segments.size(); ++i) {
    const auto &seg = segments[i];
    if (seg.isClosed || seg.edgeIds.empty()) {
      continue;
    }

    // --- Handle startNode endpoint ---
    {
      auto firstEdgeId = seg.edgeIds.front();
      auto firstEdge = edgeById(firstEdgeId);
      bool isDeparture = (firstEdge.mFrom == seg.startNode);

      if (isDeparture) {
        const auto &outgoing = mAdjacyList.outgoingEdges(seg.startNode);
        auto it = std::find_if(
            outgoing.begin(), outgoing.end(),
            [&](const Adjacency &a) { return a.mEdgeId == firstEdgeId; });
        if (it != outgoing.end()) {
          junctionMap[seg.startNode].push_back({int(i), true, it->mAngle});
        }
      } else { // Is an arrival
        const auto &incoming = mAdjacyList.incomingEdges(seg.startNode);
        auto it = std::find_if(
            incoming.begin(), incoming.end(),
            [&](const Adjacency &a) { return a.mEdgeId == firstEdgeId; });
        if (it != incoming.end()) {
          junctionMap[seg.startNode].push_back({int(i), false, it->mAngle});
        }
      }
    }

    // --- Handle endNode endpoint ---
    if (seg.startNode != seg.endNode) {
      auto lastEdgeId = seg.edgeIds.back();
      const auto &lastEdge = mStorage.edgeById(lastEdgeId);
      bool isDeparture = (lastEdge.mFrom == seg.endNode);

      if (isDeparture) {
        const auto &outgoing = mAdjacyList.outgoingEdges(seg.endNode);
        auto it = std::find_if(
            outgoing.begin(), outgoing.end(),
            [&](const Adjacency &a) { return a.mEdgeId == lastEdgeId; });
        if (it != outgoing.end()) {
          junctionMap[seg.endNode].push_back({int(i), true, it->mAngle});
        }
      } else { // Is an arrival
        const auto &incoming = mAdjacyList.incomingEdges(seg.endNode);
        auto it = std::find_if(
            incoming.begin(), incoming.end(),
            [&](const Adjacency &a) { return a.mEdgeId == lastEdgeId; });
        if (it != incoming.end()) {
          junctionMap[seg.endNode].push_back({int(i), false, it->mAngle});
        }
      }
    }
  }

  std::map<int, int> forwardConnections;
  std::map<int, int> backwardConnections;

  // Find best connections for all junctions
  for (auto const &[nodeId, endpoints] : junctionMap) {
    std::vector<SegmentEndpoint> arrivals, departures;
    for (const auto &ep : endpoints) {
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
          ccw_diff += 2 * M_PI;
        }

        // We are looking for the smallest positive angle, which corresponds
        // to the first available departure in the CCW direction.
        if (ccw_diff < best_ccw_angle) {
          best_ccw_angle = ccw_diff;
          best_match_idx = i;
        }
      }

      // We pair with the best match found.
      // The angle tolerance check here would act as a maximum 'turn' angle.
      if (best_match_idx != -1) {
        departuresUsed[best_match_idx] = true;
        forwardConnections[in_ep.segmentIndex] =
            departures[best_match_idx].segmentIndex;
        backwardConnections[departures[best_match_idx].segmentIndex] =
            in_ep.segmentIndex;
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
    EdgePath path;

    // Trace backward to find the start of the full path
    std::vector<int> backwardChain;
    int current_seg_idx = i;
    while (backwardConnections.count(current_seg_idx)) {
      current_seg_idx = backwardConnections.at(current_seg_idx);
      if (segmentBuilt[current_seg_idx]) { // Path collision
        current_seg_idx = -1;
        break;
      }
      segmentBuilt[current_seg_idx] = true;
      backwardChain.push_back(current_seg_idx);
    }
    std::reverse(backwardChain.begin(), backwardChain.end());
    for (int idx : backwardChain) {
      path.mEdgeIds.insert(path.mEdgeIds.end(), segments[idx].edgeIds.begin(),
                           segments[idx].edgeIds.end());
    }

    // Add the starting segment
    path.mEdgeIds.insert(path.mEdgeIds.end(), segments[i].edgeIds.begin(),
                         segments[i].edgeIds.end());

    // Trace forward to find the rest of the path
    current_seg_idx = i;
    while (forwardConnections.count(current_seg_idx)) {
      current_seg_idx = forwardConnections.at(current_seg_idx);
      if (segmentBuilt[current_seg_idx]) { // Path collision
        current_seg_idx = -1;
        break;
      }
      segmentBuilt[current_seg_idx] = true;
      path.mEdgeIds.insert(path.mEdgeIds.end(),
                           segments[current_seg_idx].edgeIds.begin(),
                           segments[current_seg_idx].edgeIds.end());
    }

    bool isSingleSegment = backwardChain.empty() && (current_seg_idx == int(i));

    // Check for closure
    const auto &first_seg =
        segments[backwardChain.empty() ? i : backwardChain.front()];
    const auto &last_seg =
        segments[current_seg_idx == -1
                     ? (forwardConnections.count(i) ? forwardConnections[i] : i)
                     : current_seg_idx];

    bool segmentMatch = (&first_seg == &last_seg);

    // Closed if:
    // 1. Original segmentw as already a closed loop
    // 2. Not a single segment AND first and last segments match
    // 3. Forward traced collided (current_seg_idx == -1),  indicating a loop
    path.mIsClosed = segments[i].isClosed ||
                     (!isSingleSegment && segmentMatch) ||
                     current_seg_idx == -1;

    if (!path.isEmpty()) {
      finalPaths.push_back(std::move(path));
    }
  }

  return finalPaths;
}

int PathGraph::innerRemoveEdge(EdgeId edgeId, NodeId originId) {
  if (!mStorage.mayHaveEdge(edgeId)) {
    return FL_MISS;
  }

  auto &edge = mStorage.mEdges[edgeId];

  removeEdgeFromAdjacencyLists(edgeId, edge.mFrom, edge.mTo);
  edge.deactivate();

  if (edge.mFrom != originId && !isNodeConnected(edge.mFrom)) {
    removeNode(edge.mFrom);
  }
  if (edge.mTo != originId && !isNodeConnected(edge.mTo)) {
    removeNode(edge.mTo);
  }

  return FL_SUCCESS;
}

void PathGraph::updateEdgeCurvesForNode(NodeId nodeId, Point oldPosition,
                                        Point newPosition) {
  auto diff = newPosition - oldPosition;

  std::vector<EdgeId> modified;

  if (mAdjacyList.hasList(nodeId)) {
    for (const auto &adj : mAdjacyList.outgoingEdges(nodeId)) {
      const auto &edge = edgeById(adj.mEdgeId);
      const auto &edgeData = mStorage.edgeDataById(adj.mEdgeId);
      if (!edge || !edgeData.mCtrl.movable()) {
        continue;
      }

      mStorage.mEdgeData[adj.mEdgeId] = {edgeData.mCtrl.moved_by(0, diff)};
      modified.push_back(adj.mEdgeId);
    }

    for (const auto &adj : mAdjacyList.incomingEdges(nodeId)) {
      const auto &edge = edgeById(adj.mEdgeId);
      const auto &edgeData = mStorage.edgeDataById(adj.mEdgeId);
      if (!edge || !edgeData.mCtrl.movable()) {
        continue;
      } else if (edgeData.mCtrl.m_cmd == CurveCmd::QUAD) {
        mStorage.mEdgeData[adj.mEdgeId] = {edgeData.mCtrl.moved_by(0, diff)};
        modified.push_back(adj.mEdgeId);
      } else {
        mStorage.mEdgeData[adj.mEdgeId] = {edgeData.mCtrl.moved_by(1, diff)};
        modified.push_back(adj.mEdgeId);
      }
    }
  }

  for (auto e : modified) {
    updateAdjacencyAnglesForEdge(e);
  }
}

void PathGraph::updateAdjacencyAnglesForEdge(EdgeId edgeId) {
  const auto &edge = edgeById(edgeId);
  if (!edge) {
    FL_ASSERT(false);
    return;
  }

  auto angles = priv::calculateAngles(*this, edgeId, edge);
  if (!angles) {
    FL_ASSERT(false);
    return;
  }

  for (auto &adj : mAdjacyList.mOutgoingEdges[edge.mFrom]) {
    if (adj.mEdgeId == edgeId) {
      adj.mAngle = angles->first;
      break;
    }
  }
  for (auto &adj : mAdjacyList.mIncomingEdges[edge.mTo]) {
    if (adj.mEdgeId == edgeId) {
      adj.mAngle = angles->second;
      break;
    }
  }
}

void PathGraph::addEdgeToAdjacencyLists(EdgeId edgeId, NodeId fromNodeId,
                                        NodeId toNodeId) {
  if (!mAdjacyList.hasList(fromNodeId) || !mAdjacyList.hasList(toNodeId)) {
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

  mAdjacyList.mOutgoingEdges[fromNodeId].push_back(
      Adjacency{edgeId, angles->first});
  mAdjacyList.mIncomingEdges[toNodeId].push_back(
      Adjacency{edgeId, angles->second});
}

void PathGraph::removeEdgeFromAdjacencyLists(EdgeId edgeId, NodeId fromNodeId,
                                             NodeId toNodeId) {
  if (mAdjacyList.hasList(fromNodeId)) {
    auto &outgoing = mAdjacyList.mOutgoingEdges[fromNodeId];
    outgoing.erase(std::remove_if(outgoing.begin(), outgoing.end(),
                                  [edgeId](const Adjacency &adj) {
                                    return adj.mEdgeId == edgeId;
                                  }),
                   outgoing.end());
  }

  if (mAdjacyList.hasList(toNodeId)) {
    auto &incoming = mAdjacyList.mIncomingEdges[toNodeId];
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
  std::swap(mAdjacyList, newList);

  auto edgeId = 0;
  for (const auto &edge : mStorage.mEdges) {
    if (edge) {
      addEdgeToAdjacencyLists(edgeId, edge.mFrom, edge.mTo);
    }
    edgeId++;
  }
}

} // namespace flbool
