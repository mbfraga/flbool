// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#include "fl_path_graph_storage.h"

#include "fl_curve.h"

namespace flbool {

namespace priv {

// A private helper that implements the public Sink interface
class GraphBuilder : public IPathSink {
public:
  GraphBuilder(RawGraph &g) : m_graph(g) {}

  void move_to(double x, double y) {
    // Only areas are operated on, so open figures are implicitly closed
    close();
    m_last_pt = {x, y};
    m_last_move_pt = m_last_pt;
    m_last_move_node_id = m_graph.add_node(m_last_move_pt);
    m_current_node_id = m_last_move_node_id;
  }

  void line_to(double x, double y) {
    auto newPt = Point(x, y);
    connect_command(m_last_pt, newPt, CurveCtrl::make_line());
    m_last_pt = newPt;
  }

  void quad_to(double c0x, double c0y, double x, double y) {
    auto newPt = Point(x, y);
    connect_command(m_last_pt, newPt, CurveCtrl::make_quad(Point(c0x, c0y)));
    m_last_pt = newPt;
  }

  void cubic_to(double c0x, double c0y, double c1x, double c1y, double x,
               double y) {
    auto newPt = Point(x, y);
    connect_command(m_last_pt, newPt,
                    CurveCtrl::make_cubic(Point(c0x, c0y), Point(c1x, c1y)));
    m_last_pt = newPt;
  }

  void close() {
    // Connect current position back to last move position
    if (m_current_node_id != -1 && m_last_move_node_id != -1 &&
        m_current_node_id != m_last_move_node_id) {
      m_graph.add_edge(m_current_node_id, m_last_move_node_id,
                      CurveCtrl::make_line());
    }
    // Drawing may continue from the start of the figure without a move_to
    m_last_pt = m_last_move_pt;
    m_current_node_id = -1; // Reset current position
  }

private:
  void connect_command(Point from, Point to, CurveCtrl &&ctrl) {
    if (m_current_node_id == -1) {
      m_last_move_pt = from;
      m_last_move_node_id = m_graph.add_node(from);
      m_current_node_id = m_last_move_node_id;
    }

    if (epsilon_equals(m_last_move_pt, to)) {
      m_graph.add_edge(m_current_node_id, m_last_move_node_id, std::move(ctrl));

      // Keep the start node, the figure may continue and return to it again
      m_current_node_id = m_last_move_node_id;
    } else {
      auto targetNodeId = m_graph.add_node(to);
      m_graph.add_edge(m_current_node_id, targetNodeId, std::move(ctrl));
      m_current_node_id = targetNodeId;
    }
  }

private:
  RawGraph &m_graph;
  Point m_last_pt;
  Point m_last_move_pt;

  NodeId m_current_node_id = -1;
  NodeId m_last_move_node_id = -1;
};

} // namespace priv

RawGraph RawGraph::build_from_source(const IPathSource &source) {
  RawGraph result;
  {
    auto builder = priv::GraphBuilder(result);
    source.stream_to(builder);
    // The last figure may have been left open
    builder.close();
  }
  return result;
}

std::optional<Curve> RawGraph::curve_for(const Node &n1, const Node &n2,
                                        const EdgeData &data) const {
  if (!n1 || !n2) {
    return {};
  }
  switch (data.mCtrl.type()) {
  case CurveCmd::QUAD: {
    if (auto pt = std::get_if<Point>(&data.mCtrl.m_details)) {
      return Curve::make_quad(n1.pt(), *pt, n2.pt());
    }
    FL_ASSERT(false);
    return Curve::make_line(n1.pt(), n2.pt());
  }
  case CurveCmd::CUBIC: {
    if (auto pts = std::get_if<Bezier3::Cmds>(&data.mCtrl.m_details)) {
      return Curve::make_cubic(n1.pt(), pts->m_p0, pts->m_p1, n2.pt());
    }
    return Curve::make_line(n1.pt(), n2.pt());
  }
  default: {
    return Curve::make_line(n1.pt(), n2.pt());
  }
  }
  return {};
}

} // namespace flbool
