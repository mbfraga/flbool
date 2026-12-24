// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#pragma once

#include <cstddef>
#include <span>
#include <utility>
#include <vector>

#include "fl_curve.h"
#include "fl_geometry.h"
#include "fl_types.h"

#include "../include/flbool/fl_path_source.h"

namespace flbool {

using NodeId = int;
using EdgeId = int;

struct Node {
  // Null constructor
  Node() = default;
  Node(Point pt) : mPt(pt), mActive(true) {}

  inline explicit operator bool() const { return active(); }
  [[nodiscard]] inline bool active() const { return mActive; }
  [[nodiscard]] inline const Point &pt() const { return mPt; }

  Point mPt;
  bool mActive = false;
};

struct Edge {
  // Null constructor
  Edge() = default;
  Edge(NodeId from, NodeId to) : mFrom(from), mTo(to) {}

  inline explicit operator bool() const { return active(); }
  [[nodiscard]] inline bool active() const { return mFrom >= 0 && mTo >= 0; }

  NodeId mFrom = -1;
  NodeId mTo = -1;
};

struct EdgeData {
  CurveCtrl mCtrl;
};

struct RawGraph {
  [[nodiscard]] static RawGraph build_from_source(const IPathSource &source);

  /// Whether no coordinate is NaN or further than `limit` from 0
  [[nodiscard]] bool is_within(double limit) const;

  [[nodiscard]] bool mayHaveNode(NodeId id) const {
    return id >= 0 && size_t(id) < mNodes.size();
  }
  [[nodiscard]] bool mayHaveEdge(EdgeId id) const {
    return id >= 0 && size_t(id) < mEdges.size();
  }

  [[nodiscard]] const Node &nodeById(NodeId id) const {
    if (id < 0 || size_t(id) >= mNodes.size()) {
      static const Node nullNode{};
      return nullNode;
    }
    return mNodes[id];
  }

  [[nodiscard]] const Edge &edgeById(EdgeId id) const {
    if (id < 0 || size_t(id) >= mEdges.size()) {
      static const Edge nullEdge{};
      return nullEdge;
    }
    return mEdges[id];
  }

  [[nodiscard]] const EdgeData &edgeDataById(EdgeId id) const {
    if (id < 0 || size_t(id) >= mEdgeData.size()) {
      static const EdgeData nullData{};
      return nullData;
    }
    return mEdgeData[id];
  }

  NodeId add_node(Point pt) {
    mNodes.push_back({pt});
    return int(mNodes.size()) - 1;
  }

  EdgeId add_edge(NodeId from, NodeId to, CurveCtrl ctrl) {
    mEdges.push_back(Edge{from, to});
    mEdgeData.push_back(EdgeData{std::move(ctrl)});
    return int(mEdges.size()) - 1;
  }

  std::vector<Node> mNodes;
  std::vector<Edge> mEdges;
  std::vector<EdgeData> mEdgeData;
};

/// Incoming and outgoing edges of every node, in the order of the graph.
///
/// Built once for the whole graph, so that they only need a few allocations.
class AdjacencyLists {
 public:
  AdjacencyLists() = default;
  explicit AdjacencyLists(const RawGraph &graph);

  [[nodiscard]] std::span<const EdgeId> incomingEdges(NodeId id) const {
    return mIncoming.edgesOf(id);
  }
  [[nodiscard]] std::span<const EdgeId> outgoingEdges(NodeId id) const {
    return mOutgoing.edgesOf(id);
  }

 private:
  struct Lists {
    Lists() = default;
    /// @param[in] node - which node of an edge has it in its list
    Lists(const RawGraph &graph, NodeId Edge::*node);

    [[nodiscard]] std::span<const EdgeId> edgesOf(NodeId id) const {
      if (id < 0 || size_t(id) + 1 >= mStarts.size()) {
        return {};
      }
      const auto start = mStarts[size_t(id)];
      return std::span(mEdges).subspan(start, mStarts[size_t(id) + 1] - start);
    }

    std::vector<EdgeId> mEdges;   ///< Sorted by node
    std::vector<size_t> mStarts;  ///< By node, and the end of the last one
  };

  Lists mIncoming;
  Lists mOutgoing;
};

}  // namespace flbool
