// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#include "../include/flbool/fl_boolean_op.h"
#include "../include/flbool/fl_path_source.h"
#include "fl_boolean_op_priv.h"

#include <algorithm>

#include "fl_edge_store.h"
#include "fl_geometry.h"
#include "fl_path_graph.h"
#include "fl_path_graph_cookie_util.h"
#include "fl_path_graph_storage.h"
#include "fl_stable_snap_round.h"

namespace flbool {

namespace priv {

inline std::pair<bool, bool> is_in_winding(int w0, int w1,
                                           WindingOperator windingOperator) {
  auto in0 = false;
  auto in1 = false;

  switch (windingOperator) {
  case WindingOperator::NonZero: {
    in0 = w0 != 0;
    in1 = w1 != 0;
    break;
  }
  case WindingOperator::EvenOdd: {
    in0 = (w0 & 1) != 0;
    in1 = (w1 & 1) != 0;
    break;
  }
  case WindingOperator::Positive: {
    in0 = w0 > 0;
    in1 = w1 > 0;
    break;
  }
  case WindingOperator::Negative: {
    in0 = w0 < 0;
    in1 = w1 < 0;
    break;
  }
  default: {
    // TODO: no custom winding operator
    // in0 = windingOperator(w0);
    // in1 = windingOperator(w1);
    break;
  }
  }

  return {in0, in1};
}

static std::pair<bool, bool>
is_inc_out_boolean(bool ina0, bool ina1, bool inb0, bool inb1,
                   BooleanOperator booleanOperator) {
  // Incoming & outgoing:
  //      inca = !ina0 && ina1;
  //      outa = ina0 && !ina1;
  //      incb = !inb0 && inb1;
  //      outb = inb0 && !inb1;
  // Union:
  //      inc = (inca && !inb0) || (incb && !ina0);
  //      out = (outa && !inb1) || (outb && !ina1);
  // Intersection:
  //      inc = (inca && inb1) || (incb && ina1);
  //      out = (outa && inb0) || (outb && ina0);
  // Exclusion:
  //      inc = (inca && !inb0 && !inb1) || (outb && ina0 && ina1) ||
  //          (incb && !ina0 && !ina1) || (outa && inb0 && inb1);
  //      isOut = (outa && !inb0 && !inb1) || (incb && ina0 && ina1) ||
  //          (outb && !ina0 && !ina1) || (inca && inb0 && inb1);
  // AWithoutB:
  //      inc = (inca && !inb1) || (outb && ina1);
  //      out = (outa && !inb0) || (incb && ina0);
  // BWithoutA:
  //      inc = (incb && !ina1) || (outa && inb1);
  //      out = (outb && !ina0) || (inca && inb0);
  auto inc = false;
  auto out = false;

  switch (booleanOperator) {
  case BooleanOperator::Union: {
    inc = !ina0 && !inb0 && (ina1 || inb1);
    out = !ina1 && !inb1 && (ina0 || inb0);
    break;
  }
  case BooleanOperator::Intersection: {
    inc = ina1 && inb1 && (!ina0 || !inb0);
    out = ina0 && inb0 && (!ina1 || !inb1);
    break;
  }
  case BooleanOperator::Exclusion: {
    inc = ina0 == inb0 && ina1 != inb1;
    out = ina0 != inb0 && ina1 == inb1;
    break;
  }
  case BooleanOperator::AWithoutB: {
    inc = ina1 && !inb1 && (!ina0 || inb0);
    out = ina0 && !inb0 && (!ina1 || inb1);
    break;
  }
  case BooleanOperator::BWithoutA: {
    inc = !ina1 && inb1 && (ina0 || !inb0);
    out = !ina0 && inb0 && (ina1 || !inb1);
    break;
  }
  }

  return {inc, out};
}

template <typename SweepEventT>
static std::pair<bool, bool> is_inc_out(const SweepEventT &ev,
                                        const BooleanOptions &opts,
                                        std::vector<SweepEventT> &statusQueue) {
  if (ev.m_winding == 0) {
    // Quickly reject inactive segments
    return {false, false};
  }

  auto wa0 = 0;
  auto wa1 = 0;
  auto wb0 = 0;
  auto wb1 = 0;

  auto isDone = false;

  // Iterate backwards (substract windings)
  for (auto it = statusQueue.rbegin(); it != statusQueue.rend(); ++it) {
    auto &status = *it;
    if (status.event_segment_equals(ev)) {
      if (status.m_data.m_cookie.m_path_id == 0) {
        wa0 -= status.m_winding;
      } else {
        wb0 -= status.m_winding;
      }

      it->m_winding = 0;
      isDone = true;

    } else if (!isDone) {
      // Sum all previous windings
      if (status.m_data.m_cookie.m_path_id == 0) {
        wa1 -= status.m_winding;
      } else {
        wb1 -= status.m_winding;
      }
    } else {
      break;
    }
  }

  // Add previous to current winding
  wa0 += wa1;
  wb0 += wb1;

  const auto [ina0, ina1] = is_in_winding(wa0, wa1, opts.m_winding_opA);
  const auto [inb0, inb1] = is_in_winding(wb0, wb1, opts.m_winding_opB);

  return is_inc_out_boolean(ina0, ina1, inb0, inb1, opts.m_operator);
}

} // namespace priv

RawGraph boolean_op(const RawGraph &a, const RawGraph &b,
                    const BooleanOptions &opts) {
  if (a.mEdges.empty()) {
    return b;
  } else if (b.mEdges.empty()) {
    return a;
  }

  auto prec = 1.0 / opts.m_snap_round_tolerance;
  std::optional<EdgeStore> edgeStore;

  {
    PathStoreContainer container;
    std::vector<SubSegRef> lvl1_segments;
    Level1StoreBuilder lvl1(prec, container, lvl1_segments);

    lvl1.simplify_graph_to_store(0, a, opts.m_simplify_tolerance,
                                 opts.m_split_quad_tolerance);
    lvl1.simplify_graph_to_store(1, b, opts.m_simplify_tolerance,
                                 opts.m_split_quad_tolerance);
    edgeStore = EdgeStore(std::move(container), std::move(lvl1_segments));
  }
  StableSnapRound::run_partial(*edgeStore, prec, opts.m_flatten_tolerance);
  auto queue = StableSnapRound::create_sweep_event_queue(*edgeStore, prec);

  std::vector<StableSnapRound::SweepEvent> status;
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
      if (qev.m_left) {
        std::cout << "L" << std::endl;
        status.push_back(qev);
        std::ranges::sort(status, StableSnapRound::SweepEvent::StatusCompare{});
      } else {
        // Find the left status
        auto indexF = std::ranges::find_if(
            status, [&qev](const StableSnapRound::SweepEvent &a) -> bool {
              return a.orig_segment_equals(qev); //< why no key compare here?
            });

        if (indexF == status.end()) {
          FL_ASSERT(false);
          continue;
        }

        const auto &index = *indexF;

        // Add region according to winding rule

        const auto [inc, out] = priv::is_inc_out(index, opts, status);

        if (inc || out) {
          [[maybe_unused]] auto const ref = qev.m_data;

          auto p0 = index.event_p0();
          auto p1 = index.event_p1();
          NodeId fromId = -1;
          NodeId toId = -1;

          // TODO: I should be able to ignore all points before?

          if (auto kv = findFunnyPoint(p0); kv != pts.end()) {
            fromId = kv->id;
          } else {
            fromId = graph.addNode(p0);
            std::cout << "ADD NODE: " << fromId << ":" << p0.x << " " << p0.y
                      << std::endl;
            pts.push_back({p0, fromId});
          }
          if (auto kv = findFunnyPoint(p1); kv != pts.end()) {
            toId = kv->id;
          } else {
            toId = graph.addNode(p1);
            std::cout << "ADD NODE: " << toId << ":" << p1.x << " " << p1.y
                      << std::endl;
            pts.push_back({p1, toId});
          }

          FL_ASSERT(fromId >= 0);
          FL_ASSERT(toId >= 0);

          auto cookie = index.m_data.m_cookie;
          cookie.m_reverse = index.m_original_is_reverse;

          if (inc) {
            std::cout << "CONNECT: " << fromId << " -> " << toId << std::endl;
            graph.connectNodes(
                fromId, toId, CurveCtrl::make_cookie(std::move(cookie)), false);
          } else if (out) {
            std::cout << "CONNECT: " << fromId << " -> " << toId << std::endl;
            cookie.m_reverse = !cookie.m_reverse;
            graph.connectNodes(
                toId, fromId, CurveCtrl::make_cookie(std::move(cookie)), false);
          }
        }

        std::cout << "R" << std::endl;
        // Finally remove the event
        status.erase(indexF);
      }
    }
  }

  return PathGraphCookieUtil::replaceCookies(graph, *edgeStore, opts.m_stitch);
}

int boolean_op(std::vector<const IPathSource *> paths, BooleanOptions opts,
               IPathSink *result) {
  if (!result) {
    return -1;
  }

  if (paths.empty()) {
    return 0;
  }

  if (paths.size() == 1) {
    paths.front()->stream_to(*result);
    return 0;
  }

  auto it = paths.begin();
  const IPathSource *pathA = nullptr;
  while (it != paths.end()) {
    auto pathPtr = *it;
    if (pathPtr && pathPtr->number_of_commands() > 0) {
      pathA = (*it);
      ++it;
      break;
    }
    ++it;
  }

  if (!pathA) {
    return -1;
  }

  auto current = RawGraph::build_from_source(*pathA);

  // TODO I think certain ops could be made more efficient than this.

  while (it != paths.end()) {
    auto pathPtr = *it;
    if (!pathPtr || pathPtr->number_of_commands() == 0) {
      it++;
      continue;
    }

    auto tmpB = RawGraph::build_from_source(*(*it));
    current = boolean_op(current, tmpB, opts);
    it++;
  }

  PathGraph(std::move(current)).write_to_sink(*result);
  return 0;
}

} // namespace flbool
