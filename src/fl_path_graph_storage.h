// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#pragma once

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

  void deactivate() { mActive = false; }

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

  void deactivate() {
    mFrom = -1;
    mTo = -1;
  }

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

/// Edge at a node, with the angle of its tangent there
struct Adjacency {
  EdgeId mEdgeId = -1;
  double mAngle = 0.0;
};

struct AdjacencyLists {
  [[nodiscard]] bool hasList(NodeId id) const {
    return id >= 0 && size_t(id) < mIncomingEdges.size();
  }
  [[nodiscard]] const std::vector<Adjacency> &incomingEdges(NodeId id) const {
    if (id < 0 || size_t(id) >= mIncomingEdges.size()) {
      static const std::vector<Adjacency> dummy;
      return dummy;
    }
    return mIncomingEdges[id];
  }

  [[nodiscard]] const std::vector<Adjacency> &outgoingEdges(NodeId id) const {
    if (id < 0 || size_t(id) >= mOutgoingEdges.size()) {
      static const std::vector<Adjacency> dummy;
      return dummy;
    }
    return mOutgoingEdges[id];
  }

  int pushList() {
    mIncomingEdges.emplace_back();
    mOutgoingEdges.emplace_back();
    return FL_SUCCESS;
  }

  std::vector<Adjacency> takeIncomingFor(NodeId id) {
    if (id < 0 || size_t(id) >= mIncomingEdges.size()) {
      return {};
    }
    std::vector<Adjacency> out;
    std::swap(out, mIncomingEdges[id]);
    return out;
  }

  std::vector<Adjacency> takeOutgoingFor(NodeId id) {
    if (id < 0 || size_t(id) >= mOutgoingEdges.size()) {
      return {};
    }
    std::vector<Adjacency> out;
    std::swap(out, mOutgoingEdges[id]);
    return out;
  }

  std::vector<std::vector<Adjacency>> mIncomingEdges;
  std::vector<std::vector<Adjacency>> mOutgoingEdges;
};

} // namespace flbool
