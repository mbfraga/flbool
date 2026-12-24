// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#pragma once

#include <vector>

#include "fl_path_graph_storage.h"
#include "fl_types.h"

namespace flbool {

class PathGraph {
 public:
  PathGraph() = default;
  PathGraph(RawGraph &&coreData);

  [[nodiscard]] bool empty() const;

  [[nodiscard]] size_t numberOfEdges() const;

  [[nodiscard]] inline const Node &nodeById(NodeId id) const {
    return mStorage.nodeById(id);
  }
  [[nodiscard]] inline const Edge &edgeById(EdgeId id) const {
    return mStorage.edgeById(id);
  }
  [[nodiscard]] inline const EdgeData &edgeDataById(EdgeId id) const {
    return mStorage.edgeDataById(id);
  }

  [[nodiscard]] size_t numOfIncomingEdges(NodeId nodeId) const;
  [[nodiscard]] size_t numOfOutgoingEdges(NodeId nodeId) const;
  [[nodiscard]] std::vector<EdgeId> edgesBetweenNodes(NodeId fromNodeId,
                                                      NodeId toNodeId) const;

  NodeId addNode(Point pt);
  int removeNode(NodeId nodeId);

  EdgeId connectNodes(NodeId fromNodeId, NodeId toNodeId, CurveCtrl &&ctrl,
                      bool rectify = true);
  int removeEdge(EdgeId edgeId);
  int replaceEdgeCtrl(EdgeId edgeId, CurveCtrl &&ctrl);

  [[nodiscard]] bool isNodeConnected(NodeId nodeId) const;

  /// Calls `op(NodeId, const Node &) -> VisitRes` for every active node
  template <typename Op> void forEachNode(Op &&op) const {
    for (size_t i = 0; i < mStorage.mNodes.size(); ++i) {
      const auto nodeId = NodeId(i);
      if (const auto &node = nodeById(nodeId)) {
        if (op(nodeId, node) == e_FL_KILL_VISIT) {
          return;
        }
      }
    }
  }

  [[nodiscard]] std::optional<Curve> curveFor(EdgeId id) const;

  [[nodiscard]] inline const RawGraph &rawGraph() const { return mStorage; }
  [[nodiscard]] inline const AdjacencyLists &adjacencyLists() const {
    return mAdjacyList;
  }

  /// Validates that storage and adjacency graphs are all synchronized in terms
  /// of sizes (all refernces will point to something
  bool simpleValidate() const;

  /// Path consisting of contiguous edges.
  struct EdgePath {
    [[nodiscard]] inline bool isEmpty() const { return mEdgeIds.empty(); }
    [[nodiscard]] inline size_t size() const { return mEdgeIds.size(); }

    std::vector<EdgeId> mEdgeIds;
    bool mIsClosed = false;
  };

  [[nodiscard]] std::vector<EdgePath> findAllPaths() const;

  void write_to_sink(IPathSink& sink);

 private:
  int innerRemoveEdge(EdgeId edgeId, NodeId originId = -1);

  void updateAdjacencyAnglesForEdge(EdgeId edgeId);
  void updateAdjacencyAnglesForNode(NodeId nodeId);

  void addEdgeToAdjacencyLists(EdgeId edgeId, NodeId fromNodeId,
                               NodeId toNodeId);
  void removeEdgeFromAdjacencyLists(EdgeId edgeId, NodeId fromNodeId,
                                    NodeId toNodeId);

  void regenerateAdjacencyLists();

 private:
  RawGraph mStorage;
  AdjacencyLists mAdjacyList;
};

}  // namespace flbool
