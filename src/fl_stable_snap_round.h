// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#pragma once

#include <vector>

#include "fl_bezier.h"
#include "fl_curve_base_types.h"
#include "fl_edge_sweep_event.h"
#include "fl_geometry.h"
#include <fl_edge_store.h>

namespace flbool {

namespace StableSnapRound {

struct Result {
  enum class State : std::uint8_t { EMPTY, PARTIAL, FULL };

  State m_state;
  std::vector<PointI> m_pins;
  std::vector<PointI> m_magnets;
  std::vector<Point> m_intersections;
};

struct CookiedEdge {
  Segment m_segment;
  PathCookie m_cookie;
};

struct SweepEventInfo {
  static constexpr bool kUseWinding = true;
  struct EdgeData {
    PathCookie m_cookie; ///< wrapped like this for compatibility
  };

  using EdgeType = Segment;

  // unused
  static const Segment &segment(const EdgeType &original) { return original; }
  static EdgeData data(const EdgeType &original) { return {}; }
  static int winding(const EdgeType &original) { return 1; }
};

// TODO this templatization may be unnecessary. Keeping this till I get the
// general idea working
using SweepEvent = EdgeSweepEvent<SweepEventInfo>;

/// Run partial snap round. Stops after calculating intersections, does not
/// generate output segments.
///
/// This second step needs to be ran manually. This is useful if you want to
/// avoid generating intermediate output lines.
///
/// For now we pass a mutable backStore. This is because we want to only
/// generate flattened quad edges if necessary and we do that through
/// the backStore to simplify Cookie generation. There is still a way
/// to do this that doesn't require mutation but for now this is just
/// more flexible until I get the right results.
Result run_partial(EdgeStore &edgeStore, double precision);

/// Combines intersection calculations with the generation of sweep
/// events that can be used during the boolean operation.
std::vector<SweepEvent> create_sweep_event_queue(const Result &partialResult,
                                                 const EdgeStore &edgeStore,
                                                 double precision);

} // namespace StableSnapRound

} // namespace flbool
