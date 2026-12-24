// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#pragma once

#include <span>
#include <utility>
#include <vector>

#include "fl_path_graph_storage.h"

namespace flbool {

/// Graph that does not change anymore, with the edges of every node
class PathGraph {
 public:
  PathGraph() = default;
  explicit PathGraph(RawGraph &&coreData);

  [[nodiscard]] inline const Node &nodeById(NodeId id) const {
    return mStorage.nodeById(id);
  }
  [[nodiscard]] inline const Edge &edgeById(EdgeId id) const {
    return mStorage.edgeById(id);
  }
  [[nodiscard]] inline const EdgeData &edgeDataById(EdgeId id) const {
    return mStorage.edgeDataById(id);
  }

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
  RawGraph mStorage;
  AdjacencyLists mAdjacencyLists;
};

/// The same for the graph that the sweep creates
class CookieGraph {
 public:
  explicit CookieGraph(RawCookieGraph &&coreData)
      : mStorage{std::move(coreData)}, mAdjacencyLists{mStorage} {}

  [[nodiscard]] const RawCookieGraph &rawGraph() const { return mStorage; }
  [[nodiscard]] const AdjacencyLists &adjacencyLists() const {
    return mAdjacencyLists;
  }

 private:
  RawCookieGraph mStorage;
  AdjacencyLists mAdjacencyLists;
};

}  // namespace flbool
