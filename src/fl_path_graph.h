// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#pragma once

#include <span>
#include <vector>

#include "fl_path_graph_storage.h"

namespace flbool {

class PathGraph {
 public:
  PathGraph() = default;
  PathGraph(RawGraph &&coreData);

  [[nodiscard]] inline const Node &nodeById(NodeId id) const {
    return mStorage.nodeById(id);
  }
  [[nodiscard]] inline const Edge &edgeById(EdgeId id) const {
    return mStorage.edgeById(id);
  }
  [[nodiscard]] inline const EdgeData &edgeDataById(EdgeId id) const {
    return mStorage.edgeDataById(id);
  }

  NodeId addNode(Point pt);

  /// Returns -1 if a node does not exist, or if the edge would be a line that
  /// has no length
  EdgeId connectNodes(NodeId fromNodeId, NodeId toNodeId, CurveCtrl &&ctrl);

  [[nodiscard]] inline const RawGraph &rawGraph() const { return mStorage; }
  [[nodiscard]] inline const AdjacencyLists &adjacencyLists() const {
    return mAdjacencyLists;
  }

  /// Path consisting of contiguous edges.
  struct EdgePath {
    std::span<const EdgeId> mEdgeIds;
    bool mIsClosed = false;
  };

  /// All paths of a graph. Can be moved, but not copied.
  struct EdgePaths {
    EdgePaths() = default;
    EdgePaths(EdgePaths &&) = default;
    EdgePaths &operator=(EdgePaths &&) = default;

    std::vector<EdgeId> mEdgeIds;
    std::vector<EdgePath> mPaths;  ///< Refer to `mEdgeIds`
  };

  /// Splits the graph into paths that together have every edge once. They are
  /// all closed if every node has as many incoming as outgoing edges.
  [[nodiscard]] EdgePaths findAllPaths() const;

  void write_to_sink(IPathSink &sink) const;

 private:
  void addEdgeToAdjacencyLists(EdgeId edgeId,
                               NodeId fromNodeId,
                               NodeId toNodeId);

  void regenerateAdjacencyLists();

 private:
  RawGraph mStorage;
  AdjacencyLists mAdjacencyLists;
};

}  // namespace flbool
