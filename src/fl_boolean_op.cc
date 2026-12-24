// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#include "../include/flbool/fl_boolean_op.h"
#include "../include/flbool/fl_path_source.h"
#include "fl_boolean_op_priv.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <utility>
#include <vector>

#include "fl_assert.h"
#include "fl_edge_store.h"
#include "fl_geometry.h"
#include "fl_path_graph.h"
#include "fl_path_graph_cookie_util.h"
#include "fl_path_graph_slivers.h"
#include "fl_path_graph_storage.h"
#include "fl_stable_snap_round.h"

namespace flbool {

namespace {

/// Whether a region with this winding number is inside of the path
bool is_inside(int winding, WindingOperator windingOperator) {
  switch (windingOperator) {
    case WindingOperator::NonZero:
      return winding != 0;
    case WindingOperator::EvenOdd:
      return (winding & 1) != 0;
    case WindingOperator::Positive:
      return winding > 0;
    case WindingOperator::Negative:
      return winding < 0;
  }
  return false;
}

/// Whether a region is inside of the result, given whether it is inside of
/// each path
bool is_in_result(bool inA, bool inB, BooleanOperator booleanOperator) {
  switch (booleanOperator) {
    case BooleanOperator::Union:
      return inA || inB;
    case BooleanOperator::Intersection:
      return inA && inB;
    case BooleanOperator::Exclusion:
      return inA != inB;
    case BooleanOperator::AWithoutB:
      return inA && !inB;
    case BooleanOperator::BWithoutA:
      return inB && !inA;
  }
  return false;
}

/// Segments that cross the sweep line, sorted along it.
///
/// Every event shifts part of the status and right events sum the windings
/// after their segment. So only pointers are sorted, and windings are kept in
/// separate arrays that are fast to sum.
class SweepStatus {
 public:
  using SweepEvent = StableSnapRound::SweepEvent;

  /// Adds a left event, which has to outlive the status
  void insert(const SweepEvent &left) {
    const auto it =
        std::upper_bound(m_events.begin(), m_events.end(), &left, is_before);
    const auto offset = it - m_events.begin();
    const bool isA = left.m_data.m_cookie.m_path_id == 0;

    m_events.insert(it, &left);
    m_windings_a.insert(m_windings_a.begin() + offset,
                        isA ? left.m_winding : 0);
    m_windings_b.insert(m_windings_b.begin() + offset,
                        isA ? 0 : left.m_winding);
  }

  /// Index of the first segment equal to `left`, or -1 if there is none.
  ///
  /// It can come from another left event if segments overlap.
  [[nodiscard]] std::ptrdiff_t find(const SweepEvent &left) const {
    auto it =
        std::lower_bound(m_events.begin(), m_events.end(), &left, is_before);
    if (it == m_events.end() || !(*it)->event_segment_equals(left)) {
      // Only if the order is inconsistent. That is rare, but happens if cross
      // products are too large for a double (coordinates of about 1e9 pixels),
      // or if rounded segments still cross each other by less than a pixel.
      it = std::find_if(m_events.begin(), m_events.end(),
                        [&left](const SweepEvent *ev) {
                          return ev->event_segment_equals(left);
                        });
    }
    return it == m_events.end() ? -1 : it - m_events.begin();
  }

  [[nodiscard]] const SweepEvent &event_at(std::ptrdiff_t index) const {
    return *m_events[size_t(index)];
  }

  void erase(std::ptrdiff_t index) {
    m_events.erase(m_events.begin() + index);
    m_windings_a.erase(m_windings_a.begin() + index);
    m_windings_b.erase(m_windings_b.begin() + index);
  }

  /// Whether the result has the segment at `index` as an incoming or
  /// outgoing edge.
  ///
  /// `index` has to be the first of its equal segments. They are handled as
  /// one, so their windings are reset and the others are not added again.
  std::pair<bool, bool> take_inc_out(std::ptrdiff_t index,
                                     const BooleanOptions &opts) {
    const auto first = size_t(index);
    if (m_windings_a[first] == 0 && m_windings_b[first] == 0) {
      // Quickly reject inactive segments
      return {false, false};
    }

    auto last = first + 1;
    while (last < m_events.size() &&
           m_events[last]->event_segment_equals(*m_events[first])) {
      ++last;
    }

    // Subtract the windings of everything after the segments, and then those of
    // the segments as well
    int wa1 = 0;
    int wb1 = 0;
    for (size_t i = last; i < m_events.size(); ++i) {
      wa1 -= m_windings_a[i];
      wb1 -= m_windings_b[i];
    }

    int wa0 = wa1;
    int wb0 = wb1;
    for (size_t i = first; i < last; ++i) {
      wa0 -= std::exchange(m_windings_a[i], 0);
      wb0 -= std::exchange(m_windings_b[i], 0);
    }

    // The result has an edge if only one side of the segments is inside of it
    const bool in0 =
        is_in_result(is_inside(wa0, opts.m_winding_opA),
                     is_inside(wb0, opts.m_winding_opB), opts.m_operator);
    const bool in1 =
        is_in_result(is_inside(wa1, opts.m_winding_opA),
                     is_inside(wb1, opts.m_winding_opB), opts.m_operator);

    return {!in0 && in1, in0 && !in1};
  }

 private:
  static bool is_before(const SweepEvent *a, const SweepEvent *b) {
    return SweepEvent::StatusCompare{}(*a, *b);
  }

  std::vector<const SweepEvent *> m_events;
  std::vector<int> m_windings_a;  ///< 0 for segments of path B
  std::vector<int> m_windings_b;  ///< 0 for segments of path A
};

}  // namespace

EdgeStore create_edge_store(const RawGraph &a,
                            const RawGraph &b,
                            const BooleanOptions &opts) {
  PathStoreContainer container;
  std::vector<SubSegRef> lvl1_segments;
  Level1StoreBuilder lvl1(1.0 / opts.m_snap_round_tolerance, container,
                          lvl1_segments);

  lvl1.simplify_graph_to_store(0, a, opts.m_simplify_tolerance,
                               opts.m_split_quad_tolerance);
  lvl1.simplify_graph_to_store(1, b, opts.m_simplify_tolerance,
                               opts.m_split_quad_tolerance);
  return EdgeStore(std::move(container), std::move(lvl1_segments));
}

PathGraph sweep(const std::vector<StableSnapRound::SweepEvent> &queue,
                const BooleanOptions &opts) {
  /// Left event, along with the index of its point
  struct LeftEvent {
    const StableSnapRound::SweepEvent *m_event = nullptr;
    int m_point_index = -1;
  };

  // By key, which both events of a segment share. Keys start at 1.
  std::vector<LeftEvent> leftEvents(queue.size() / 2 + 1);
  SweepStatus status;
  PathGraph graph;

  // Events are sorted by point and on the snap rounding grid, so events at the
  // same point are consecutive. Points are numbered in that order, and only get
  // a node when they are used.
  std::vector<NodeId> pointNodes;
  Point currentPoint;

  auto nodeAt = [&pointNodes, &graph](int pointIndex, const Point &pt) {
    auto &nodeId = pointNodes[size_t(pointIndex)];
    if (nodeId < 0) {
      nodeId = graph.addNode(pt);
    }
    return nodeId;
  };

  for (const auto &qev : queue) {
    const auto point = qev.event_p0();
    if (pointNodes.empty() || point.x != currentPoint.x ||
        point.y != currentPoint.y) {
      pointNodes.push_back(-1);
      currentPoint = point;
    }
    const int pointIndex = int(pointNodes.size()) - 1;

    if (qev.m_left) {
      leftEvents[size_t(qev.key())] = {&qev, pointIndex};
      status.insert(qev);
    } else {
      const auto *left = leftEvents[size_t(qev.key())].m_event;
      const auto statusIndex = left ? status.find(*left) : -1;

      if (statusIndex < 0) {
        FL_ASSERT(false);
        continue;
      }

      const auto &segment = status.event_at(statusIndex);

      // Add region according to winding rule

      const auto [inc, out] = status.take_inc_out(statusIndex, opts);

      if (inc || out) {
        const int fromIndex = leftEvents[size_t(segment.key())].m_point_index;
        const NodeId fromId = nodeAt(fromIndex, segment.event_p0());
        const NodeId toId = nodeAt(pointIndex, segment.event_p1());

        FL_ASSERT(fromId >= 0);
        FL_ASSERT(toId >= 0);

        auto cookie = segment.m_data.m_cookie;
        cookie.m_reverse = segment.m_original_is_reverse;

        if (inc) {
          graph.connectNodes(fromId, toId,
                             CurveCtrl::make_cookie(std::move(cookie)));
        } else {
          cookie.m_reverse = !cookie.m_reverse;
          graph.connectNodes(toId, fromId,
                             CurveCtrl::make_cookie(std::move(cookie)));
        }
      }

      // Finally remove the event
      status.erase(statusIndex);
    }
  }

  return graph;
}

RawGraph boolean_op(const RawGraph &a,
                    const RawGraph &b,
                    const BooleanOptions &opts) {
  // If only one is empty, the operator still decides what is left of the other
  if (a.mEdges.empty() && b.mEdges.empty()) {
    return {};
  }

  auto edgeStore = create_edge_store(a, b, opts);
  StableSnapRound::run_partial(edgeStore, opts.m_flatten_tolerance);
  auto graph = sweep(StableSnapRound::create_sweep_event_queue(
                         edgeStore, 1.0 / opts.m_snap_round_tolerance),
                     opts);

  if (opts.m_stitch && opts.m_remove_slivers) {
    graph = remove_slivers(std::move(graph), a, b, opts);
  }
  return PathGraphCookieUtil::replaceCookies(graph, edgeStore, opts.m_stitch,
                                             opts.m_snap_round_tolerance);
}

BooleanStatus boolean_op(std::vector<const IPathSource *> paths,
                         BooleanOptions opts,
                         IPathSink *result) {
  if (!result) {
    return BooleanStatus::NoResult;
  }

  // Written so that NaN is rejected too. The inverse of the snap round
  // tolerance is infinite if it is too small.
  if (!(opts.m_snap_round_tolerance > 0) ||
      !std::isfinite(opts.m_snap_round_tolerance) ||
      !std::isfinite(1.0 / opts.m_snap_round_tolerance) ||
      !(opts.m_flatten_tolerance > 0)) {
    return BooleanStatus::InvalidTolerance;
  }

  std::erase(paths, nullptr);

  if (paths.empty()) {
    return BooleanStatus::Ok;
  }

  if (paths.size() == 1) {
    paths.front()->stream_to(*result);
    return BooleanStatus::Ok;
  }

  // Further out, doubles are too coarse for the pixels and results get wrong.
  // Cross products must not overflow either.
  const double maxCoord = std::min(1e14 * opts.m_snap_round_tolerance, 1e150);

  auto current = RawGraph::build_from_source(*paths.front());
  if (!current.is_within(maxCoord)) {
    return BooleanStatus::InvalidCoordinate;
  }

  // TODO I think certain ops could be made more efficient than this.

  for (auto it = std::next(paths.begin()); it != paths.end(); ++it) {
    const auto next = RawGraph::build_from_source(**it);
    if (!next.is_within(maxCoord)) {
      return BooleanStatus::InvalidCoordinate;
    }
    current = boolean_op(current, next, opts);

    // The direction of the result says nothing about the winding of the inputs
    opts.m_winding_opA = WindingOperator::NonZero;
  }

  PathGraph(std::move(current)).write_to_sink(*result);
  return BooleanStatus::Ok;
}

}  // namespace flbool
