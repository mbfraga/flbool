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
///    quads, and conics by cubics first.
/// 2. Find all intersections with stable snap rounding, which moves points to a
///    grid. Curves are flattened where something is close.
/// 3. Sweep over the resulting segments, and keep those with the inside of the
///    result on only one side. They are the edges of a graph.
/// 4. Remove slivers between outlines that almost overlap.
/// 5. Replace the segments with the parts of the original curves that they come
///    from, and stitch consecutive parts of the same curve.
/// 6. Traverse the graph to write the figures of the result.
///
/// What to expect from it:
/// - Curves of the result are parts of the original ones, also cubics and
///   conics. The approximations are only used to find where to split them.
/// - Snap rounding is robust in degenerate cases such as shared edges, but
///   points can move slightly, see `BooleanOptions::m_snap_round_tolerance`.
/// - The default tolerances are meant for units of about a pixel. For anything
///   else, use `BooleanOptions::with_pixel_tolerance`.
/// - Thin regions and gaps between two paths are removed by default, see
///   `BooleanOptions::m_remove_slivers`. Within a single path they are kept, so
///   one with outlines that almost overlap can come out in many pieces.
/// - Arcs of circles and ellipses are conics, see `IPathSink::conic_to`. As
///   cubics they are not exact, and a rotated circle is not equal to itself.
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
///         times the snap round tolerance, or if the weight of a conic is not
///         positive and finite. Internal failures are not reported:
///         the result is still written, but may be wrong in places. In debug
///         builds of the library, or if it is built with
///         `FL_ENABLE_RUNTIME_ASSERTS`, they stop the program instead.
FLBOOL_API BooleanStatus boolean_op(std::vector<const IPathSource *> paths,
                                    BooleanOptions opts,
                                    IPathSink *result);

/// Cuts lines and curves with an area, and writes the parts of them that are
/// inside or outside of it into `result`.
///
/// Together, both sides have every part of `lines` exactly once. The order and
/// direction of `lines` are kept, and curves are only split where they cross
/// the outline. As in `boolean_op`, points are rounded, and parts smaller than
/// that are dropped.
///
/// @param[in] lines   - Figures are not filled. Open ones stay open, and closed
///                      ones are closed outlines: their closing line is clipped
///                      too, and they stay closed if nothing is cut off.
/// @param[in] area    - Always an area, so open figures are implicitly closed
/// @param[in] side    - Which parts to keep
/// @param[in] opts    - Only for the tolerances, and `m_winding_opA` is the
///                      winding operator of `area`
/// @param[out] result - The path of `IPathSink::source` is always 0, for
///                      `lines`
///
/// @return The same as `boolean_op`
FLBOOL_API BooleanStatus clip_lines(const IPathSource &lines,
                                    const IPathSource &area,
                                    ClipSide side,
                                    const BooleanOptions &opts,
                                    IPathSink *result);

}  // namespace flbool
