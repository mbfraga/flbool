// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#pragma once

#include <cstddef>
#include <span>
#include <variant>
#include <vector>

#include "fl_assert.h"
#include "fl_curve.h"
#include "fl_curve_base_types.h"
#include "fl_geometry.h"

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
  [[nodiscard]] bool is_line() const {
    return std::holds_alternative<SegmentCmds>(mCtrl.m_details);
  }

  CurveCtrl mCtrl;
  SegmentSource mSource;
};

/// Nodes and edges, without what the edges look like
struct GraphBase {
  [[nodiscard]] bool mayHaveNode(NodeId id) const {
    return id >= 0 && size_t(id) < mNodes.size();
  }
  [[nodiscard]] bool mayHaveEdge(EdgeId id) const {
    return id >= 0 && size_t(id) < mEdges.size();
  }

  [[nodiscard]] const Node &nodeById(NodeId id) const {
    FL_ASSERT(mayHaveNode(id));
    return mNodes[size_t(id)];
  }

  [[nodiscard]] const Edge &edgeById(EdgeId id) const {
    FL_ASSERT(mayHaveEdge(id));
    return mEdges[size_t(id)];
  }

  NodeId add_node(Point pt) {
    mNodes.push_back({pt});
    return int(mNodes.size()) - 1;
  }

  std::vector<Node> mNodes;
  std::vector<Edge> mEdges;
};

/// What to do with figures that do not end with a `close`
enum struct OpenFigures {
  Close,  ///< Only areas are operated on, so close them as well
  Keep,   ///< Only `close` leads back to the node where a figure starts. If it
          ///< is there already, that is a line without length.
};

/// Graph of a path, where every edge is a curve
struct RawGraph : GraphBase {
  /// @param[in] pathIndex - for the sources of the edges
  [[nodiscard]] static RawGraph build_from_source(
      const IPathSource &source,
      int pathIndex = -1,
      OpenFigures openFigures = OpenFigures::Close);

  /// Whether no coordinate is NaN or further than `limit` from 0, and all
  /// weights are positive and finite
  [[nodiscard]] bool is_valid(double limit) const;

  [[nodiscard]] const EdgeData &edgeDataById(EdgeId id) const {
    FL_ASSERT(mayHaveEdge(id));
    return mEdgeData[size_t(id)];
  }

  EdgeId add_edge(NodeId from, NodeId to, const EdgeData &data) {
    mEdges.push_back(Edge{from, to});
    mEdgeData.push_back(data);
    return int(mEdges.size()) - 1;
  }

  std::vector<EdgeData> mEdgeData;
};

[[nodiscard]] Curve curve_of(const RawGraph &graph, EdgeId id);

/// Graph between the sweep and stitching, where every edge refers to a part of
/// an original curve
struct RawCookieGraph : GraphBase {
  [[nodiscard]] const PathCookie &cookieById(EdgeId id) const {
    FL_ASSERT(mayHaveEdge(id));
    return mCookies[size_t(id)];
  }

  /// All figures are closed, so there are never more nodes than edges
  void reserve(size_t edgeCount) {
    mNodes.reserve(edgeCount);
    mEdges.reserve(edgeCount);
    mCookies.reserve(edgeCount);
  }

  EdgeId add_edge(NodeId from, NodeId to, const PathCookie &cookie) {
    mEdges.push_back(Edge{from, to});
    mCookies.push_back(cookie);
    return int(mEdges.size()) - 1;
  }

  std::vector<PathCookie> mCookies;
};

/// Incoming and outgoing edges of every node, in the order of the graph.
///
/// Built once for the whole graph, so that they only need a few allocations.
class AdjacencyLists {
 public:
  AdjacencyLists() = default;
  explicit AdjacencyLists(const GraphBase &graph);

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
    Lists(const GraphBase &graph, NodeId Edge::*node);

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
