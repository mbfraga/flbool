// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#include "fl_path_graph_storage.h"

#include <cmath>
#include <cstddef>
#include <numeric>
#include <variant>

#include "fl_assert.h"
#include "fl_curve.h"

namespace flbool {

namespace priv {

/// Adds the commands of a path to a graph.
///
/// Drawing without a move_to starts at (0, 0), or at the start of the last
/// figure if there is one.
class GraphBuilder : public IPathSink {
 public:
  GraphBuilder(RawGraph &g, int pathIndex, OpenFigures openFigures)
      : m_graph(g), m_path_index(pathIndex), m_open_figures(openFigures) {}

  void move_to(double x, double y) override {
    finish_figure();
    ++m_command;
    m_last_pt = {x, y};
    m_last_move_pt = m_last_pt;
    m_last_move_node_id = m_graph.add_node(m_last_move_pt);
    m_current_node_id = m_last_move_node_id;
  }

  void line_to(double x, double y) override {
    auto newPt = Point(x, y);
    connect_command(m_last_pt, newPt, CurveCtrl::make_line());
    m_last_pt = newPt;
  }

  void quad_to(double c0x, double c0y, double x, double y) override {
    auto newPt = Point(x, y);
    connect_command(m_last_pt, newPt, CurveCtrl::make_quad(Point(c0x, c0y)));
    m_last_pt = newPt;
  }

  void cubic_to(double c0x,
                double c0y,
                double c1x,
                double c1y,
                double x,
                double y) override {
    auto newPt = Point(x, y);
    connect_command(m_last_pt, newPt,
                    CurveCtrl::make_cubic(Point(c0x, c0y), Point(c1x, c1y)));
    m_last_pt = newPt;
  }

  void close() override { close_figure(m_command++); }

  /// Has to be called at the end, as the last figure may have been left open
  void finish_figure() {
    if (m_open_figures == OpenFigures::Close) {
      close_figure(-1);  // No command draws the line
    }
  }

 private:
  void close_figure(int command) {
    // Connect current position back to last move position
    if (m_current_node_id != -1 && m_last_move_node_id != -1 &&
        m_current_node_id != m_last_move_node_id) {
      m_graph.add_edge(m_current_node_id, m_last_move_node_id,
                       {CurveCtrl::make_line(), {m_path_index, command}});
    }
    // Drawing may continue from the start of the figure without a move_to
    m_last_pt = m_last_move_pt;
    m_current_node_id = -1;  // Reset current position
  }

  void connect_command(Point from, Point to, const CurveCtrl &ctrl) {
    const EdgeData data{ctrl, {m_path_index, m_command++}};
    if (m_current_node_id == -1) {
      m_last_move_pt = from;
      m_last_move_node_id = m_graph.add_node(from);
      m_current_node_id = m_last_move_node_id;
    }

    // Exact, as the size of the grid is not known here. Otherwise `close` adds
    // a line, however short it is.
    if (m_open_figures == OpenFigures::Close && equals(m_last_move_pt, to)) {
      m_graph.add_edge(m_current_node_id, m_last_move_node_id, data);

      // Keep the start node, the figure may continue and return to it again
      m_current_node_id = m_last_move_node_id;
    } else {
      auto targetNodeId = m_graph.add_node(to);
      m_graph.add_edge(m_current_node_id, targetNodeId, data);
      m_current_node_id = targetNodeId;
    }
  }

  RawGraph &m_graph;
  int m_path_index;
  OpenFigures m_open_figures;
  int m_command = 0;  ///< Index of the next one
  Point m_last_pt;
  Point m_last_move_pt;

  NodeId m_current_node_id = -1;
  NodeId m_last_move_node_id = -1;
};

}  // namespace priv

RawGraph RawGraph::build_from_source(const IPathSource &source,
                                     int pathIndex,
                                     OpenFigures openFigures) {
  RawGraph result;
  priv::GraphBuilder builder(result, pathIndex, openFigures);
  source.stream_to(builder);
  builder.finish_figure();
  return result;
}

bool RawGraph::is_within(double limit) const {
  // False for NaN
  auto isWithin = [limit](const Point &pt) {
    return std::abs(pt.x) <= limit && std::abs(pt.y) <= limit;
  };

  for (const auto &node : mNodes) {
    if (!isWithin(node.pt())) {
      return false;
    }
  }
  for (const auto &data : mEdgeData) {
    if (const auto *quad = std::get_if<Bezier2::Cmds>(&data.mCtrl.m_details)) {
      if (!isWithin(*quad)) {
        return false;
      }
    } else if (const auto *cubic =
                   std::get_if<Bezier3::Cmds>(&data.mCtrl.m_details)) {
      if (!isWithin(cubic->m_p0) || !isWithin(cubic->m_p1)) {
        return false;
      }
    }
  }
  return true;
}

Curve curve_of(const RawGraph &graph, EdgeId id) {
  const auto &details = graph.edgeDataById(id).mCtrl.m_details;
  const auto p0 = graph.nodeById(graph.edgeById(id).mFrom).pt();
  const auto pn = graph.nodeById(graph.edgeById(id).mTo).pt();
  if (const auto *quad = std::get_if<Bezier2::Cmds>(&details)) {
    return Curve::make_quad(p0, *quad, pn);
  }
  if (const auto *cubic = std::get_if<Bezier3::Cmds>(&details)) {
    return Curve::make_cubic(p0, cubic->m_p0, cubic->m_p1, pn);
  }
  return Curve::make_line(p0, pn);
}

AdjacencyLists::AdjacencyLists(const GraphBase &graph)
    : mIncoming(graph, &Edge::mTo), mOutgoing(graph, &Edge::mFrom) {}

AdjacencyLists::Lists::Lists(const GraphBase &graph, NodeId Edge::*node)
    : mStarts(graph.mNodes.size() + 1, 0) {
  // Count the edges of each node, and add them up to where its list ends
  size_t count = 0;
  for (const auto &edge : graph.mEdges) {
    if (edge) {
      FL_ASSERT(graph.mayHaveNode(edge.*node));
      ++mStarts[size_t(edge.*node)];
      ++count;
    }
  }
  std::partial_sum(mStarts.begin(), mStarts.end(), mStarts.begin());

  // Fill the lists from the back, which moves the ends to the starts
  mEdges.resize(count);
  for (size_t i = graph.mEdges.size(); i-- > 0;) {
    if (const auto &edge = graph.mEdges[i]) {
      mEdges[--mStarts[size_t(edge.*node)]] = EdgeId(i);
    }
  }
}

}  // namespace flbool
