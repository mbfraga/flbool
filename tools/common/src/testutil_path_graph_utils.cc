// Copyright (C) 2026 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#include "testutil_path_graph_utils.h"
#include "testutil_path_traverser.h"

#include "fl_path_graph.h"
#include "fl_path_graph_storage.h"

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
      outGraph.add_edge(currentNodeId, lastMoveNodeId, std::move(ctrl));

      currentNodeId = lastMoveNodeId;
      lastMoveNodeId = -1;
    } else {
      auto targetNodeId = outGraph.add_node(to);
      outGraph.add_edge(currentNodeId, targetNodeId, std::move(ctrl));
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
                                flbool::CurveCtrl::make_line());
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
      if (const auto &edge = graph.edgeById(e)) {
        const auto &edgeData = graph.edgeDataById(e);
        if (firstEdge) {
          auto startNode = graph.nodeById(edge.mFrom);
          auto startPt = startNode.pt();
          path.move_to(startPt.x, startPt.y);
          firstEdge = false;
        }

        auto to = graph.nodeById(edge.mTo);
        auto toPt = BLPoint(to.pt().x, to.pt().y);

        switch (edgeData.mCtrl.type()) {
          case flbool::CurveCmd::LINE: {
            path.line_to(toPt);
            break;
          }
          case flbool::CurveCmd::QUAD: {
            if (auto c0 = std::get_if<flbool::Bezier2::Cmds>(
                    &edgeData.mCtrl.m_details)) {
              path.quad_to(c0->x, c0->y, toPt.x, toPt.y);
            } else {
              path.line_to(toPt);
            }
            break;
          }
          case flbool::CurveCmd::CUBIC: {
            if (auto cmds = std::get_if<flbool::Bezier3::Cmds>(
                    &edgeData.mCtrl.m_details)) {
              auto c0 = BLPoint(cmds->m_p0.x, cmds->m_p0.y);
              auto c1 = BLPoint(cmds->m_p1.x, cmds->m_p1.y);
              path.cubic_to(c0, c1, toPt);
            } else {
              path.line_to(toPt);
            }
            break;
          }
          case flbool::CurveCmd::COOKIE: {
            // remove -- only for debug
            path.line_to(toPt);
            break;
          }
          default: {
            break;
          }
        }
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
