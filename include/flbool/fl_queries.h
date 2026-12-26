// Copyright (C) 2026 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#pragma once

#include <optional>
#include <vector>

#include "fl_base_types.h"
#include "fl_export.h"
#include "fl_path_source.h"

namespace flbool {

/// Questions about paths that do not need a new path as the answer.
///
/// As in `boolean_op`, paths are areas, and open figures are implicitly closed.

/// Whether the result of `boolean_op` would have an area, or be empty. The
/// arguments are the same, except for `result`. Faster, as nothing is stitched
/// or written.
///
/// The operator decides which question this answers:
/// - `Intersection`: do A and B overlap? Not if they only touch.
/// - `AWithoutB`: is a part of A outside of B? If not, A is inside of B.
/// - `Exclusion`: is there a difference between A and B? If not, they are the
///   same area, however it is drawn.
///
/// Thin regions do not count by default, see
/// `BooleanOptions::m_remove_slivers`.
FLBOOL_API BooleanStatus has_area(const std::vector<const IPathSource *> &paths,
                                  BooleanOptions opts,
                                  bool *result);

/// Area of a path as it is drawn, positive for figures that go from the x to
/// the y axis, and negative for the opposite direction. Exact for curves,
/// except for rounding errors.
///
/// Parts count as often as figures go around them. So for the area of a path
/// that overlaps itself, resolve it first: call `boolean_op` with only that
/// path. The area of a result is never negative.
[[nodiscard]] FLBOOL_API double signed_area(const IPathSource &path);

struct PathBounds {
  double m_left;
  double m_top;  ///< Smallest y
  double m_right;
  double m_bottom;  ///< Largest y
};

/// Smallest box around a path. Unlike control points, the curves themselves
/// always touch it. Null if nothing is drawn.
[[nodiscard]] FLBOOL_API std::optional<PathBounds> bounds(
    const IPathSource &path);

/// How often the figures of a path go around a point, positive for the same
/// direction as in `signed_area`. Not specified for points on the outline.
/// Every call reads the whole path.
[[nodiscard]] FLBOOL_API int winding_at(const IPathSource &path,
                                        double x,
                                        double y);

/// Whether a point is inside of a path. Not specified for points on the
/// outline.
[[nodiscard]] FLBOOL_API bool contains(
    const IPathSource &path,
    double x,
    double y,
    WindingOperator winding = WindingOperator::NonZero);

}  // namespace flbool
