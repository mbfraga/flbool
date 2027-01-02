// Copyright (C) 2026 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#include "testutil_path_graph_utils.h"
#include "testutil_path_traverser.h"

#include "fl_path_graph.h"
#include "fl_path_graph_storage.h"

#include <variant>

namespace testutil {

namespace PathGraphUtils {

inline flbool::Point point_from_bl(BLPoint p) {
  return {p.x, p.y};
}

int add_path_to_graph(const BLPath &path, flbool::RawGraph &outGraph) {
  if (path.is_empty()) {
    return -1;
  }

  flbool::NodeId currentNodeId = -1;
  flbool::NodeId lastMoveNodeId = -1;
  flbool::Point lastMovePt;

  auto connect_command = [&currentNodeId, &lastMoveNodeId, &lastMovePt,
                          &outGraph](flbool::Point from, flbool::Point to,
                                     flbool::CurveCtrl &&ctrl) {
    if (currentNodeId == -1) {
      lastMoveNodeId = outGraph.add_node(from);
    }

    if (epsilon_equals(lastMovePt, to)) {
      outGraph.add_edge(currentNodeId, lastMoveNodeId, {ctrl, {}});

      currentNodeId = lastMoveNodeId;
      lastMoveNodeId = -1;
    } else {
      auto targetNodeId = outGraph.add_node(to);
      outGraph.add_edge(currentNodeId, targetNodeId, {ctrl, {}});
      currentNodeId = targetNodeId;
    }
  };

  PathTraverser::traversePath(
      path.view(), [&](const PathTraverser::State &state) {
        switch (state.mCmd) {
          case PathTraverser::Cmd::e_NO_OP:
            break;
          case PathTraverser::Cmd::e_FIRST_MOVE_TO:
          case PathTraverser::Cmd::e_MOVE_TO:
            lastMovePt = point_from_bl(state.mP0);
            lastMoveNodeId = outGraph.add_node(lastMovePt);
            currentNodeId = lastMoveNodeId;
            break;
          case PathTraverser::Cmd::e_LINE_TO:
            connect_command(point_from_bl(state.mP0), point_from_bl(state.mP1),
                            flbool::CurveCtrl::make_line());
            break;
          case PathTraverser::Cmd::e_QUAD_TO:
            connect_command(
                point_from_bl(state.mP0), point_from_bl(state.mP2),
                flbool::CurveCtrl::make_quad({point_from_bl(state.mP1)}));
            break;
          case PathTraverser::Cmd::e_CUBIC_TO:
            connect_command(
                point_from_bl(state.mP0), point_from_bl(state.mP3),
                flbool::CurveCtrl::make_cubic(point_from_bl(state.mP1),
                                              point_from_bl(state.mP2)));
            break;
          case PathTraverser::Cmd::e_CLOSE:
            // Connect current position back to last move position
            if (currentNodeId != -1 && lastMoveNodeId != -1 &&
                currentNodeId != lastMoveNodeId) {
              outGraph.add_edge(currentNodeId, lastMoveNodeId,
                                {flbool::CurveCtrl::make_line(), {}});
            }
            currentNodeId = -1;  // Reset current position
            break;
        }
      });

  return 0;
}

BLPath graph_to_path(const flbool::PathGraph &graph) {
  BLPath result;

  const auto paths = graph.findAllPaths();
  for (const auto &p : paths.mPaths) {
    bool firstEdge = true;
    BLPath path;

    for (auto e : p.mEdgeIds) {
      const auto &edge = graph.edgeById(e);
      if (firstEdge) {
        const auto &from = graph.nodeById(edge.mFrom).pt();
        path.move_to(from.x, from.y);
        firstEdge = false;
      }

      const auto &details = graph.edgeDataById(e).mCtrl.m_details;
      const auto &to = graph.nodeById(edge.mTo).pt();
      if (const auto *quad = std::get_if<flbool::Bezier2::Cmds>(&details)) {
        path.quad_to(quad->x, quad->y, to.x, to.y);
      } else if (const auto *cubic =
                     std::get_if<flbool::Bezier3::Cmds>(&details)) {
        path.cubic_to(cubic->m_p0.x, cubic->m_p0.y, cubic->m_p1.x,
                      cubic->m_p1.y, to.x, to.y);
      } else if (const auto *conic =
                     std::get_if<flbool::Conic::Cmds>(&details)) {
        path.conic_to(conic->m_p1.x, conic->m_p1.y, to.x, to.y,
                      conic->shape_weight());
      } else {
        path.line_to(to.x, to.y);
      }
    }
    if (p.mIsClosed) {
      path.close();
    }
    result.add_path(path);
  }
  return result;
}

flbool::RawGraph graph_from_circle(BLCircle circle, bool rev) {
  BLPath path;
  path.add_circle(circle,
                  rev ? BL_GEOMETRY_DIRECTION_CCW : BL_GEOMETRY_DIRECTION_CW);
  flbool::RawGraph out;
  add_path_to_graph(path, out);
  return out;
}

flbool::RawGraph graph_from_rect(BLRect rect, bool rev) {
  BLPath path;
  path.add_rect(rect,
                rev ? BL_GEOMETRY_DIRECTION_CCW : BL_GEOMETRY_DIRECTION_CW);
  flbool::RawGraph out;
  add_path_to_graph(path, out);
  return out;
}

}  // namespace PathGraphUtils

}  // namespace testutil
