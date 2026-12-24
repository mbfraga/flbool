// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#pragma once

#include <fl_types.h>

#include <vector>

#include "fl_curve.h"
#include "fl_flags.h"
#include "fl_geometry.h"

#include "../include/flbool/fl_path_source.h"

namespace flbool {

using NodeId = int;
using EdgeId = int;

enum Flag : std::size_t { e_EntityActive = 0 };

struct Node {
  // Null constructor
  Node() = default;
  Node(Point pt) : mPt(pt), mFlags{e_EntityActive} {}

  void activate() { mFlags.set(e_EntityActive); }
  void deactivate() { mFlags.clear(e_EntityActive); }

  inline explicit operator bool() const { return active(); }
  [[nodiscard]] inline bool active() const {
    return mFlags.test(e_EntityActive);
  }
  [[nodiscard]] inline const Point &pt() const { return mPt; }

  Point mPt;
  Flags mFlags;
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

  [[nodiscard]] std::optional<Curve> curve_for(const Node &n1, const Node &n2,
                                               const EdgeData &data) const;
  [[nodiscard]] std::optional<Curve> curve_for(const Edge &edge,
                                               const EdgeData &data) const {
    if (!edge) {
      return {};
    }
    return curve_for(nodeById(edge.mFrom), nodeById(edge.mTo), data);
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

  int activateNode(NodeId id) {
    if (id < 0 || size_t(id) >= mNodes.size()) {
      return FL_MISS;
    }
    mNodes[size_t(id)].activate();
    return FL_SUCCESS;
  }

  int activateEdge(EdgeId edgeId, NodeId from, NodeId to) {
    if (edgeId < 0 || size_t(edgeId) >= mEdges.size()) {
      return FL_MISS;
    }
    if (activateNode(from) < FL_SUCCESS || activateNode(to) < FL_SUCCESS) {
      return FL_MISS;
    }

    mEdges[edgeId] = Edge{from, to};
    return FL_SUCCESS;
  }

  int activateEdge(EdgeId edgeId, NodeId from, NodeId to, CurveCtrl newCtrl) {
    if (activateEdge(edgeId, from, to) < FL_SUCCESS) {
      return FL_MISS;
    }
    mEdgeData[edgeId] = {newCtrl};
    return FL_SUCCESS;
  }

  std::vector<Node> mNodes;
  std::vector<Edge> mEdges;
  std::vector<EdgeData> mEdgeData;
};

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

  int clearAt(NodeId id) {
    if (id < 0 || size_t(id) >= mIncomingEdges.size()) {
      return FL_MISS;
    }
    mIncomingEdges[id].clear();
    mOutgoingEdges[id].clear();
    return FL_SUCCESS;
  }

  std::vector<std::vector<Adjacency>> mIncomingEdges;
  std::vector<std::vector<Adjacency>> mOutgoingEdges;
};

} // namespace flbool
