// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#include "../include/flbool/fl_boolean_op.h"

#include <algorithm>

#include "fl_geometry.h"
#include "fl_path_graph.h"
#include "fl_path_graph_cookie_util.h"
#include "fl_path_graph_storage.h"

namespace flbool {

RawGraph booleanOp(const RawGraph &a, const RawGraph &b,
                   const BooleanOptions &opts) {
  if (a.mEdges.empty()) {
    return b;
  } else if (b.mEdges.empty()) {
    return a;
  }

  EdgeBackStore edgeStore(snapRoundTolerance);

  edgeStore.simplifyGraphToStore(0, a, opts.m_simplify_tolerance,
                                 opts.m_flatten_tolerance);
  edgeStore.simplifyGraphToStore(1, b, opts.m_simplify_tolerance,
                                 opts.m_flatten_tolerance);

  auto queue = StableSnapRound2::createSweepEventQueue(edgeStore);

  std::vector<StableSnapRound2::SweepEvent> status;
  PathGraph graph;

  struct FunnyPoint {
    bool operator==(const FunnyPoint &b) const {
      return epsilon_equals(pt, b.pt);
    }
    Point pt;
    NodeId id = -1;
  };

  std::vector<FunnyPoint> pts;

  auto findFunnyPoint = [&pts](const Point &pt) {
    return std::ranges::find_if(pts, [&](const FunnyPoint &cand) {
      return epsilon_equals(cand.pt, pt);
    });
  };

  {
    for (const auto &qev : queue) {
      if (qev.mLeft) {
        status.push_back(qev);
        std::ranges::sort(status,
                          StableSnapRound2::SweepEvent::StatusCompare{});
      } else {
        // Find the left status
        auto indexF = std::ranges::find_if(
            status, [&qev](const StableSnapRound2::SweepEvent &a) -> bool {
              return a.origSegmentEquals(qev);  //< why no key compare here?
            });

        if (indexF == status.end()) {
          FL_ASSERT(false);
          continue;
        }

        const auto &index = *indexF;

        // Add region according to winding rule

        const auto [inc, out] =
            priv::isIncOut(index, opts.m_operator, opts.m_winding_opA,
                           opts.m_winding_opB, status);

        if (inc || out) {
          [[maybe_unused]] auto const ref = qev.mData;

          auto p0 = index.eventP0();
          auto p1 = index.eventP1();
          NodeId fromId = -1;
          NodeId toId = -1;

          // TODO: I should be able to ignore all points before?

          if (auto kv = findFunnyPoint(p0); kv != pts.end()) {
            fromId = kv->id;
          } else {
            fromId = graph.addNode(p0);
            pts.push_back({p0, fromId});
          }
          if (auto kv = findFunnyPoint(p1); kv != pts.end()) {
            toId = kv->id;
          } else {
            toId = graph.addNode(p1);
            pts.push_back({p1, toId});
          }

          FL_ASSERT(fromId >= 0);
          FL_ASSERT(toId >= 0);

          auto cookie = index.mData.mCookie;
          cookie.mReverse = index.mOriginalIsReverse;

          if (inc) {
            graph.connectNodes(fromId, toId,
                               CurveCtrl::make_cookie_deref(std::move(cookie)),
                               false);
          } else if (out) {
            cookie.mReverse = !cookie.mReverse;
            graph.connectNodes(toId, fromId,
                               CurveCtrl::make_cookie_deref(std::move(cookie)),
                               false);
          }
        }

        // Finally remove the event
        status.erase(indexF);
      }
    }
  }

  return PathGraphCookieUtil::replaceCookies(graph, edgeStore,
                                             stitchContiguous);
}

}  // namespace flbool
