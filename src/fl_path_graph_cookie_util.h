// Copyright (C) 2026 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#include <fl_path_graph.h>

namespace flbool {

namespace PathGraphCookieUtil {

struct EdgeBackStore;

/// Replace cookied edges in graph based on `originalSource`.
///
/// @param[in] stitchSegments - if true, tries to stitch contiguous segments
/// if possible
///
/// If Graph is available, can use its adjacency graph
RawGraph replaceCookies(const PathGraph &g, const EdgeBackStore &originalSource,
                        bool stitchSegments);

}  // namespace PathGraphCookieUtil

}  // namespace flbool
