// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#pragma once

#include <vector>

#include "fl_base_types.h"
#include "fl_export.h"
#include "fl_path_source.h"

namespace flbool {

/// Background
///
/// An operation on two paths takes these steps:
/// 1. Split curves into lines and monotonic quads. Cubics are approximated by
///    quads.
/// 2. Find all intersections with stable snap rounding, which moves points to a
///    grid. Quads are flattened for this.
/// 3. Sweep over the resulting segments, and keep those with the inside of the
///    result on only one side. They are the edges of a graph.
/// 4. Remove slivers between outlines that almost overlap.
/// 5. Replace the segments with the parts of the original curves that they come
///    from, and stitch consecutive parts of the same curve.
/// 6. Traverse the graph to write the figures of the result.
///
/// What to expect from it:
/// - Curves of the result are parts of the original ones, also cubics. The
///   approximations are only used to find where to split them.
/// - Snap rounding is robust in degenerate cases such as shared edges, but
///   points can move slightly, see `BooleanOptions::m_snap_round_tolerance`.
/// - The default tolerances are meant for units of about a pixel. For anything
///   else, use `BooleanOptions::with_pixel_tolerance`.
/// - Thin regions and gaps between two paths are removed by default, see
///   `BooleanOptions::m_remove_slivers`. Within a single path they are kept, so
///   one with outlines that almost overlap can come out in many pieces.
/// - Arcs are not supported. Convert them to cubics first.
/// - To know which curve a segment comes from, override `IPathSink::source`.
///
/// How it came to be, and ideas for the future, are in docs/background.md.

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
///                      If only one path is provided, the operator is ignored
///                      and the path is resolved: `m_winding_opA` decides what
///                      is inside, and only the outline of that is left. So the
///                      result does not cross itself, and looks the same with
///                      any fill rule except `Negative`.
///                      With more than two paths, each one is combined with the
///                      result of the ones before it. The first is A and the
///                      second is B, then the result is A and the third is B,
///                      and so on. Results are always read as `NonZero`, so
///                      `m_winding_opA` only applies to the first path.
/// @param[in] opts    - Details on which operation to perform and how.
/// @param[out] result - Main output of function. User is expected to define
///                      their own sink and pass it here.
///
/// @return `BooleanStatus::Ok` on success, also if it is a no-op. Otherwise
/// what
///         is wrong with the input, and nothing is written to `result`.
///         Coordinates are not valid if they are NaN, infinite or over 1e14
///         times the snap round tolerance. Internal failures are not reported:
///         the result is still written, but may be wrong in places. In debug
///         builds of the library, or if it is built with
///         `FL_ENABLE_RUNTIME_ASSERTS`, they stop the program instead.
FLBOOL_API BooleanStatus boolean_op(std::vector<const IPathSource *> paths,
                                    BooleanOptions opts,
                                    IPathSink *result);

}  // namespace flbool
