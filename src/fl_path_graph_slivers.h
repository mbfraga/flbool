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
/// A sliver is a loop of two sides, one from each path. A side is a chain of
/// edges from one path, without other edges at the nodes between them:
///
/// @verbatim
///              side of a -->
///            .---------------.
///   --->----o                 o---->---
///            '---------------'
///              <-- side of b
///
///   Without the sliver, both nodes lose one edge in and one out, so the
///   figures of the rest stay closed:
///
///   --->----o                 o---->---
/// @endverbatim
///
/// Two sides are a sliver if all of these are true:
///
///   1. They come from different paths, and one goes back from the end of the
///      other one to its start.
///   2. The loop is a gap, if the operation is a union.
///   3. Every point of each side is close to the other side, in the same order.
///      So the width counts, but not the length or the bounding box.
///
/// "Close" is the smallest of these, for all edges of both sides:
///
///   - `kMaxSliverWidthPixels`
///   - 1/16 of the size of the input figure that the edge comes from. Otherwise
///     the whole result of tiny figures could be a sliver.
///
/// Without a sliver, the edges next to it can become a single side, which may
/// be part of another sliver. So this repeats until there are none left:
///
/// @verbatim
///   find sides <------------------------------------.
///       |                                           |
///       v                                           |
///   find pairs that are slivers --some--> remove their edges
///       |
///     none
///       |
///       v
///     done
/// @endverbatim
///
/// Usually takes O(E log E) for E edges, as few sides meet at a node and few
/// rounds are needed.
///
/// These are kept:
///
///   - Thin parts of a single path, as someone may have drawn them.
///   - Regions that are not thin compared to the figures they come from.
///   - All regions of a union, where only gaps are removed.
///   - Thin loops with more than two sides.
///
/// @param[in] graph - result of the operation
/// @param[in] a - path that the cookies with path id 0 refer to
/// @param[in] b - path that the cookies with path id 1 refer to
CookieGraph remove_slivers(CookieGraph graph,
                           const RawGraph &a,
                           const RawGraph &b,
                           const BooleanOptions &opts);

}  // namespace flbool
