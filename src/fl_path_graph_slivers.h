// Copyright (C) 2026 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#pragma once

#include "fl_path_graph.h"
#include "flbool/fl_base_types.h"

namespace flbool {

/// Slivers are at most this wide everywhere, in pixels of the snap rounding
/// grid. The same as how far stitching may move an outline.
///
/// Curves are flattened wherever another path is this close, see
/// `StableSnapRound::run_partial`.
inline constexpr double kMaxSliverWidthPixels = 4.0;

/// Removes thin regions and gaps between the outlines of two different paths.
/// They are left over where outlines almost overlap, as those cross many times.
///
/// Thin parts of a single path are kept, someone may have drawn them. So are
/// regions that are not thin compared to the figures they come from, and all
/// regions of a union, where only gaps are removed.
///
/// @param[in] graph - result of the operation
/// @param[in] a - path that the cookies with path id 0 refer to
/// @param[in] b - path that the cookies with path id 1 refer to
CookieGraph remove_slivers(CookieGraph graph,
                           const RawGraph &a,
                           const RawGraph &b,
                           const BooleanOptions &opts);

}  // namespace flbool
