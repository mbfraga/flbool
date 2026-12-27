// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#pragma once

#include <vector>

#include "../include/flbool/fl_base_types.h"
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

/// Run partial snap round. Finds the intersections and adds their pixels to
/// `edgeStore`, but does not generate output segments. That is done by
/// `create_sweep_event_queue`, which avoids generating intermediate lines.
///
/// `edgeStore` is mutable because curves are only flattened where something is
/// close to them, and it stores where that is.
void run_partial(EdgeStore &edgeStore, const BooleanOptions &opts);

/// Combines intersection calculations with the generation of sweep
/// events that can be used during the boolean operation.
std::vector<SweepEvent> create_sweep_event_queue(const EdgeStore &edgeStore,
                                                 double precision);

}  // namespace StableSnapRound

}  // namespace flbool
