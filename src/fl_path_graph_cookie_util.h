// Copyright (C) 2026 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#pragma once

#include "fl_path_graph.h"

namespace flbool {

class EdgeStore;

namespace PathGraphCookieUtil {

/// Replaces the cookies of a graph with the curves in `edgeStore` that they
/// refer to. Every edge has to have a cookie.
///
/// @param[in] stitchSegments - if true, merges consecutive pieces of the same
/// curve, unless other edges meet between them
/// @param[in] pixelSize - size of the snap rounding grid
RawGraph replaceCookies(const PathGraph &g,
                        const EdgeStore &edgeStore,
                        bool stitchSegments,
                        double pixelSize);

}  // namespace PathGraphCookieUtil

}  // namespace flbool
