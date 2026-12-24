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

  /// Edges in either direction
  [[nodiscard]] std::vector<EdgeId> edgesBetweenNodes(NodeId fromNodeId,
                                                      NodeId toNodeId) const;

  NodeId addNode(Point pt);
  int removeNode(NodeId nodeId);

  /// Returns -1 if a node does not exist, or if the edge would be a line that
  /// has no length or already exists (in either direction)
  EdgeId connectNodes(NodeId fromNodeId, NodeId toNodeId, CurveCtrl &&ctrl);
  int removeEdge(EdgeId edgeId);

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

  [[nodiscard]] inline const RawGraph &rawGraph() const { return mStorage; }
  [[nodiscard]] inline const AdjacencyLists &adjacencyLists() const {
    return mAdjacencyLists;
  }

  /// Path consisting of contiguous edges.
  struct EdgePath {
    std::vector<EdgeId> mEdgeIds;
    bool mIsClosed = false;
  };

  /// Splits the graph into paths that together have every edge once. They are all
  /// closed if every node has as many incoming as outgoing edges.
  [[nodiscard]] std::vector<EdgePath> findAllPaths() const;

  void write_to_sink(IPathSink &sink) const;

 private:
  int innerRemoveEdge(EdgeId edgeId, NodeId originId = -1);

  void addEdgeToAdjacencyLists(EdgeId edgeId, NodeId fromNodeId,
                               NodeId toNodeId);
  void removeEdgeFromAdjacencyLists(EdgeId edgeId, NodeId fromNodeId,
                                    NodeId toNodeId);

  void regenerateAdjacencyLists();

 private:
  RawGraph mStorage;
  AdjacencyLists mAdjacencyLists;
};

}  // namespace flbool
