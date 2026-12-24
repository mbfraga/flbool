// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#pragma once

#include <vector>

#include "fl_bezier.h"
#include "fl_curve_base_types.h"
#include "fl_edge_store.h"
#include "fl_edge_sweep_event.h"

namespace flbool {

namespace StableSnapRound {

/// Rounded edge, before its sweep events are created
struct CookiedEdge {
  Segment m_segment;
  PathCookie m_cookie;
};

struct SweepEventInfo {
  static constexpr bool kUseWinding = true;
  struct EdgeData {
    /// Wrapped like this for compatibility
    /// Perhaps a pointer here would actually be better? Cookie is no longer
    /// trivially cheap
    PathCookie m_cookie;
  };
};

// TODO this templatization may be unnecessary. Keeping this till I get the
// general idea working
using SweepEvent = EdgeSweepEvent<SweepEventInfo>;

/// Run partial snap round. Finds the intersections and adds their pixels to
/// `edgeStore`, but does not generate output segments. That is done by
/// `create_sweep_event_queue`, which avoids generating intermediate lines.
///
/// `edgeStore` is mutable because quads are only flattened if necessary, and
/// the results are stored there to simplify cookie generation.
void run_partial(EdgeStore &edgeStore, double flatten_tolerance);

/// Combines intersection calculations with the generation of sweep
/// events that can be used during the boolean operation.
std::vector<SweepEvent> create_sweep_event_queue(const EdgeStore &edgeStore,
                                                 double precision);

}  // namespace StableSnapRound

}  // namespace flbool
