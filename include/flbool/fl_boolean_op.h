// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#pragma once

#include <vector>

#include "fl_base_types.h"
#include "fl_path_source.h"

namespace flbool {

/// Background
/// TODO
///
/// Originally written for fireloom_core:
/// https://gitlab.com/mbfraga/fireloom_core/-/wikis/home/code/Boolean-Ops
/// This write-up goes into more detail on the journey of this algorithm and why
/// I feel like I can call it my own approach.
///
/// It does follow what I have found is a relatively common approach, but
/// unfortunately I implemented my own without looking too much at prior art.
/// Roughly it does the following:
/// 1. Find all intersections
/// 2. Split curves at intersections
/// 3. Create graph with all curves
/// 4. Traverse graph to create resulting path
/// 5. Stitch graph
///
/// My main contributions are:
/// 1. Actually implement it and make a library available
/// 2. Restructuring stable snap round algorithm for performance
/// 3. Interesting (novel?) approach to how curves are split and when with some
///    heuristics to improve resulting details and performance
/// 4. Graph implementation is my own, for better or worse
/// 5. Stitching implementation and heuristics
///
/// Ok, I know...nothing ground breaking. But I think it is worth sharing.
///
/// I am no geometry guru. I very hastily ported the code and it shows. I will
/// do cleanup with time. I definitely want a better API.
///
/// Linesweeper may be a good candidate for what a future better approach could
/// look like, it seems to take a more elegant approach, but the final results
/// for me were mixed.
///
/// The goal of this library is to provide an easy to use boolean ops algorithm
/// that is fairly stable, even in degenerate cases; is easy to understand and
/// maintain, and performs fairly well.
///
/// Result
///
/// The results for me have been considerably better than livarot. Similar
/// accuracy in most cases, much better in cases with a significant difference
/// between small and large details on operated shapes.
///
/// No support for arcs may be a limitation for some, but I still don't see much
/// benefit for arcs once shapes are clipped. It should not be hard to add in
/// the future.
///
/// Some cases are slightly worse than what is found in figma, but they are
/// somewhat pathological. Namely, a path with outlines that almost overlap each
/// other can come out in many pieces. Between two paths this is cleaned up, see
/// `BooleanOptions::m_remove_slivers`.
///
/// Performance
///
/// Seems to perform fairly well. There are quite a few transformations of data
/// that seem a bit unnecessary.
///
/// Future
///
/// It would be nice to improve numerical stability. It was a widely ignored
/// concept in some areas.
///
/// EdgeStore requires all components to be kept mutable. I don't love that but
/// because of deferred curve splitting it is currently necessary.
///
/// PathGraph pathfinding code could use some love.
///
/// Stitching via cookies is currently a bit limited, see above.
///
/// I want to remove unnecessary code, remove as much temporary data as possible.
///
/// I would like to make a C api for this library.
///
/// I would also like to allow the option to compile with blend2d in order to
/// use its primitives and provide a more ergonomic API for use in blend2d.

///===============================================================================

/// Notes
///
/// While a lot of original ideas and code come from other implementations or
/// myself. I have been using AI to clean up code, fix bugs, improve performance.
/// So far none of the AI changes are fundamental to the core concepts of the
/// library.
///
/// Stable Snap Rounding is used to find intersections in a robust way, but it
/// may cause points to drift.
///
/// Arcs are not currently supported.
///
/// This method does not yet strictly define how operations are performed.
/// However currently only two paths are ever used to perform a single boolean
/// operation. When more than two paths are passed, n-1 sub-operations will be
/// performed. This means that Winding flags always abide by A and B, where A is
/// the first path in the first sub-operation, and the previous result in
/// subsequent ones. The previous result has its winding already resolved, so it
/// is always read as NonZero, and `m_winding_opA` only applies to the first path.
///
/// There may be room for optimization if any operations can be
/// performed by simply combining all secondary paths, but most common
/// operations lead to incorrect (unexpected) results.

///===============================================================================

/// Performs a boolean operation on `paths` as defined in `opts` and writes the
/// final path into `result`.
///
/// Source / Sink boolean operation function.
///
/// @param[in] paths   - Paths to be operated on. Null paths are ignored. Empty
///                      paths are not: they are operands with no area, so e.g.
///                      an intersection with one is empty. Open figures are
///                      implicitly closed.
///                      If no path is provided, no-op.
///                      If only one path is provided, writes that path to sink
///                      unchanged, so the winding operator is not applied.
///                      In the future it may be better to also consider this a
///                      no-op for performance
/// @param[in] opts    - Details on which operation to perform and how.
/// @param[out] result - Main output of function. User is expected to define
///                      their own sink and pass it here.
///
/// @return `BooleanStatus::Ok` on success, also if it is a no-op. Otherwise what
///         is wrong with the input, and nothing is written to `result`.
///         Coordinates are not valid if they are NaN, infinite or over 1e14 times
///         the snap round tolerance. Those of a single path are not checked.
///         Internal failures are not reported: the result is still written, but
///         may be wrong in places. With `FL_ENABLE_RUNTIME_ASSERTS`, they stop the
///         program instead.
///
/// There is definitely a better API than this, but for now this works well
/// enough
BooleanStatus boolean_op(std::vector<const IPathSource *> paths,
                         BooleanOptions opts, IPathSink *result);

} // namespace flbool
