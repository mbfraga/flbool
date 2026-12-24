// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#pragma once

#include <vector>

#include "../include/flbool/fl_base_types.h"
#include "fl_edge_store.h"
#include "fl_path_graph.h"
#include "fl_stable_snap_round.h"

namespace flbool {

RawGraph boolean_op(const RawGraph &a,
                    const RawGraph &b,
                    const BooleanOptions &opts);

// Steps of the above, only separate so that they can be timed

/// Splits the curves of both paths into lines and monotonic quads
EdgeStore create_edge_store(const RawGraph &a,
                            const RawGraph &b,
                            const BooleanOptions &opts);

/// Creates the edges of the result, with cookies instead of curves.
///
/// @param[in] queue - see `StableSnapRound::create_sweep_event_queue`
CookieGraph sweep(const std::vector<StableSnapRound::SweepEvent> &queue,
                  const BooleanOptions &opts);

}  // namespace flbool
