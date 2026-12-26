// Copyright (C) 2026 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#pragma once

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

}  // namespace flbool
