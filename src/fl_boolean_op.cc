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
#include <optional>
#include <utility>
#include <variant>
#include <vector>

#include "fl_assert.h"
#include "fl_curve.h"
#include "fl_edge_store.h"
#include "fl_folded_curves.h"
#include "fl_geometry.h"
#include "fl_path_graph.h"
#include "fl_path_graph_cookie_util.h"
#include "fl_path_graph_slivers.h"
#include "fl_path_graph_storage.h"
#include "fl_stable_snap_round.h"
#include "fl_vertex_index.h"

namespace flbool {

namespace {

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
/// a separate array, along with their sum for each block of it.
class SweepStatus {
 public:
  using SweepEvent = StableSnapRound::SweepEvent;

  /// Adds a left event, which has to outlive the status
  void insert(const SweepEvent &left) {
    const auto it =
        std::upper_bound(m_events.begin(), m_events.end(), &left, is_before);
    const auto offset = it - m_events.begin();
    const bool isA = left.m_cookie.m_path_id == 0;
    const Windings windings{isA ? left.m_winding : 0, isA ? 0 : left.m_winding};

    m_events.insert(it, &left);
    m_windings.insert(m_windings.begin() + offset, windings);

    // The last one of each block moved to the start of the next one
    m_sums.resize((m_windings.size() + kBlockSize - 1) / kBlockSize);
    const size_t block = size_t(offset) / kBlockSize;
    m_sums[block] += windings;
    for (size_t i = block + 1; i < m_sums.size(); ++i) {
      const Windings &moved = m_windings[i * kBlockSize];
      m_sums[i - 1] -= moved;
      m_sums[i] += moved;
    }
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
    // The first one of each block moves to the end of the previous one
    const size_t block = size_t(index) / kBlockSize;
    m_sums[block] -= m_windings[size_t(index)];
    for (size_t i = block + 1; i < m_sums.size(); ++i) {
      const Windings &moved = m_windings[i * kBlockSize];
      m_sums[i - 1] += moved;
      m_sums[i] -= moved;
    }

    m_events.erase(m_events.begin() + index);
    m_windings.erase(m_windings.begin() + index);
    m_sums.resize((m_windings.size() + kBlockSize - 1) / kBlockSize);
  }

  /// Winding numbers of a region, or how much a segment changes them
  struct Windings {
    int m_a = 0;  ///< 0 for segments of path B
    int m_b = 0;  ///< 0 for segments of path A

    Windings &operator+=(const Windings &other) {
      m_a += other.m_a;
      m_b += other.m_b;
      return *this;
    }
    Windings &operator-=(const Windings &other) {
      m_a -= other.m_a;
      m_b -= other.m_b;
      return *this;
    }
  };

  /// Regions on both sides of equal segments, which are handled as one
  struct Sides {
    Windings m_before;
    Windings m_after;
    size_t m_end;  ///< Index after the last of the segments
  };

  /// @param[in] index - the first of the equal segments
  [[nodiscard]] Sides sides_of(std::ptrdiff_t index) const {
    const auto first = size_t(index);
    auto last = first + 1;
    while (last < m_events.size() &&
           m_events[last]->event_segment_equals(*m_events[first])) {
      ++last;
    }

    // Subtract the windings of everything after the segments, and then those of
    // the segments as well
    Windings after;
    const size_t nextBlock = last / kBlockSize + 1;
    const size_t blockEnd = std::min(nextBlock * kBlockSize, m_windings.size());
    for (size_t i = last; i < blockEnd; ++i) {
      after -= m_windings[i];
    }
    for (size_t i = nextBlock; i < m_sums.size(); ++i) {
      after -= m_sums[i];
    }

    Windings before = after;
    for (size_t i = first; i < last; ++i) {
      before -= m_windings[i];
    }
    return {before, after, last};
  }

  /// Whether the result has the segment at `index` as an incoming or
  /// outgoing edge.
  ///
  /// `index` has to be the first of its equal segments. They are handled as
  /// one, so their windings are reset and the others are not added again.
  std::pair<bool, bool> take_inc_out(std::ptrdiff_t index,
                                     const BooleanOptions &opts) {
    const auto first = size_t(index);
    if (m_windings[first].m_a == 0 && m_windings[first].m_b == 0) {
      // Quickly reject inactive segments
      return {false, false};
    }

    const auto [before, after, end] = sides_of(index);
    for (size_t i = first; i < end; ++i) {
      m_sums[i / kBlockSize] -= std::exchange(m_windings[i], {});
    }

    // The result has an edge if only one side of the segments is inside of it
    const bool in0 = is_in_result(is_inside(before.m_a, opts.m_winding_opA),
                                  is_inside(before.m_b, opts.m_winding_opB),
                                  opts.m_operator);
    const bool in1 =
        is_in_result(is_inside(after.m_a, opts.m_winding_opA),
                     is_inside(after.m_b, opts.m_winding_opB), opts.m_operator);

    return {!in0 && in1, in0 && !in1};
  }

 private:
  static constexpr size_t kBlockSize = 64;

  static bool is_before(const SweepEvent *a, const SweepEvent *b) {
    return SweepEvent::StatusCompare{}(*a, *b);
  }

  std::vector<const SweepEvent *> m_events;
  std::vector<Windings> m_windings;  ///< Of each event
  std::vector<Windings> m_sums;      ///< Of each block of `m_windings`
};

bool has_curves(const RawGraph &graph) {
  return std::ranges::any_of(graph.mEdgeData, [](const EdgeData &data) {
    return !std::holds_alternative<SegmentCmds>(data.mCtrl.m_details);
  });
}

}  // namespace

EdgeStore create_edge_store(const RawGraph &a,
                            const RawGraph &b,
                            const BooleanOptions &opts) {
  PathStoreContainer container;
  std::vector<SubSegRef> lvl1_segments;
  Level1StoreBuilder lvl1(1.0 / opts.m_snap_round_tolerance, container,
                          lvl1_segments);

  // Nothing looks for vertices if there are only lines
  const bool needsVertices =
      kSplitCurvesAtVertices && (has_curves(a) || has_curves(b));
  const auto vertices = needsVertices ? VertexIndex({&a, &b}) : VertexIndex();

  lvl1.simplify_graph_to_store(0, a, opts.m_simplify_tolerance,
                               opts.m_split_quad_tolerance, vertices);
  lvl1.simplify_graph_to_store(1, b, opts.m_simplify_tolerance,
                               opts.m_split_quad_tolerance, vertices);
  return EdgeStore(std::move(container), std::move(lvl1_segments));
}

CookieGraph sweep(const std::vector<StableSnapRound::SweepEvent> &queue,
                  const BooleanOptions &opts) {
  /// Left event, along with the index of its point
  struct LeftEvent {
    const StableSnapRound::SweepEvent *m_event = nullptr;
    int m_point_index = -1;
  };

  // By key, which both events of a segment share. Keys start at 1.
  std::vector<LeftEvent> leftEvents(queue.size() / 2 + 1);
  SweepStatus status;
  RawCookieGraph graph;

  // Events are sorted by point and on the snap rounding grid, so events at the
  // same point are consecutive. Points are numbered in that order, and only get
  // a node when they are used.
  std::vector<NodeId> pointNodes;
  Point currentPoint;

  auto nodeAt = [&pointNodes, &graph](int pointIndex, const Point &pt) {
    auto &nodeId = pointNodes[size_t(pointIndex)];
    if (nodeId < 0) {
      nodeId = graph.add_node(pt);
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

        auto cookie = segment.m_cookie;
        cookie.m_reverse = segment.m_original_is_reverse;

        if (inc) {
          graph.add_edge(fromId, toId, cookie);
        } else {
          cookie.m_reverse = !cookie.m_reverse;
          graph.add_edge(toId, fromId, cookie);
        }
      }

      // Finally remove the event
      status.erase(statusIndex);
    }
  }

  return CookieGraph(std::move(graph));
}

std::vector<LinePiece> sweep_lines(
    const std::vector<StableSnapRound::SweepEvent> &queue,
    const EdgeStore &edgeStore,
    WindingOperator areaWinding,
    ClipSide side) {
  std::vector<const StableSnapRound::SweepEvent *> leftEvents(queue.size() / 2 +
                                                              1);
  SweepStatus status;
  std::vector<LinePiece> result;

  for (const auto &qev : queue) {
    auto &left = leftEvents[size_t(qev.key())];
    if (qev.m_left) {
      left = &qev;
      status.insert(qev);
      continue;
    }

    const auto statusIndex = left ? status.find(*left) : -1;
    if (statusIndex < 0) {
      FL_ASSERT(false);
      continue;
    }

    // Equal segments are sorted by path. So lines on the outline come before
    // it, and it is still in the status.
    const auto &cookie = left->m_cookie;
    const auto range = edgeStore.time_range_at(cookie);
    if (cookie.m_path_id == 0 && range) {
      const auto sides = status.sides_of(statusIndex);
      const bool isInside = is_inside(sides.m_before.m_b, areaWinding) ||
                            is_inside(sides.m_after.m_b, areaWinding);
      auto from = left->event_p0();
      auto to = left->event_p1();
      if (left->m_original_is_reverse) {
        std::swap(from, to);
      }
      result.push_back({cookie.m_curve_index, *range, from, to,
                        isInside == (side == ClipSide::Inside)});
    }
    status.erase(statusIndex);
  }
  return result;
}

bool has_valid_tolerances(const BooleanOptions &opts) {
  // Written so that NaN is rejected too. The inverse of the snap round
  // tolerance is infinite if it is too small.
  return opts.m_snap_round_tolerance > 0 &&
         std::isfinite(opts.m_snap_round_tolerance) &&
         std::isfinite(1.0 / opts.m_snap_round_tolerance) &&
         opts.m_flatten_tolerance > 0;
}

double max_coordinate(const BooleanOptions &opts) {
  // Further out, doubles are too coarse for the pixels and results get wrong.
  // Cross products must not overflow either.
  return std::min(1e14 * opts.m_snap_round_tolerance, 1e150);
}

CookieGraph create_result_graph(EdgeStore &edgeStore,
                                const RawGraph &a,
                                const RawGraph &b,
                                const BooleanOptions &opts) {
  StableSnapRound::run_partial(edgeStore, opts.m_flatten_tolerance);
  auto graph = sweep(StableSnapRound::create_sweep_event_queue(
                         edgeStore, 1.0 / opts.m_snap_round_tolerance),
                     opts);

  if (opts.m_stitch && opts.m_remove_slivers) {
    graph = remove_slivers(std::move(graph), a, b, opts);
  }
  return graph;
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

std::optional<Rect> bounds_of(const RawGraph &graph) {
  std::optional<Rect> result;
  for (EdgeId id = 0; graph.mayHaveEdge(id); ++id) {
    const auto box = curve_of(graph, id).bounds();
    if (!result) {
      result = box;
    }
    result->enclose(box.top_left());
    result->enclose(box.bottom_right());
  }
  return result;
}

bool is_trivially_empty(const RawGraph &a,
                        const RawGraph &b,
                        const BooleanOptions &opts) {
  if (opts.m_operator != BooleanOperator::Intersection) {
    return false;
  }
  const auto boundsA = bounds_of(a);
  const auto boundsB = bounds_of(b);
  return !boundsA || !boundsB || !boundsA->intersects(*boundsB);
}

RawGraph boolean_op(const RawGraph &a,
                    const RawGraph &b,
                    const BooleanOptions &opts) {
  // If only one is empty, the operator still decides what is left of the other
  if ((a.mEdges.empty() && b.mEdges.empty()) ||
      is_trivially_empty(a, b, opts)) {
    return {};
  }

  auto edgeStore = create_edge_store(a, b, opts);
  const auto graph = create_result_graph(edgeStore, a, b, opts);
  return PathGraphCookieUtil::replaceCookies(graph, edgeStore, opts.m_stitch,
                                             opts.m_snap_round_tolerance);
}

/// How far control points may be from a straight line for the curve to be on
/// it, in pixels of the snap rounding grid
constexpr double kMaxFoldErrorPixels = 0.1;

BooleanStatus prepare_last_step(const std::vector<const IPathSource *> &paths,
                                BooleanOptions &opts,
                                RawGraph &a,
                                RawGraph &b) {
  if (!has_valid_tolerances(opts)) {
    return BooleanStatus::InvalidTolerance;
  }

  // Paths are combined one by one on purpose, also for unions. Faster ways
  // leave more pieces where outlines almost overlap, see "Many paths" in
  // plans/performance/README.md.

  int count = 0;
  for (size_t i = 0; i < paths.size(); ++i) {
    if (!paths[i]) {
      continue;
    }
    auto next = RawGraph::build_from_source(*paths[i], int(i));
    if (!next.is_within(max_coordinate(opts))) {
      return BooleanStatus::InvalidCoordinate;
    }
    replace_folded_curves(next,
                          kMaxFoldErrorPixels * opts.m_snap_round_tolerance);
    if (++count == 1) {
      a = std::move(next);
      continue;
    }
    if (count > 2) {
      a = boolean_op(a, b, opts);
      // The direction of the result says nothing about the winding of the
      // inputs
      opts.m_winding_opA = WindingOperator::NonZero;
    }
    b = std::move(next);
  }

  if (count == 1) {
    // Resolve it by adding nothing to it
    opts.m_operator = BooleanOperator::Union;
  }
  return BooleanStatus::Ok;
}

BooleanStatus boolean_op(std::vector<const IPathSource *> paths,
                         BooleanOptions opts,
                         IPathSink *result) {
  if (!result) {
    return BooleanStatus::NoResult;
  }
  RawGraph a, b;
  const auto status = prepare_last_step(paths, opts, a, b);
  if (status == BooleanStatus::Ok) {
    PathGraph(boolean_op(a, b, opts)).write_to_sink(*result);
  }
  return status;
}

}  // namespace flbool
