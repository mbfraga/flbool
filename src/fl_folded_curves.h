// Copyright (C) 2026 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#pragma once

namespace flbool {

struct RawGraph;

/// Replaces quads and cubics that lie on a straight line and turn back on it
/// with lines.
///
/// Parts of such a curve cover each other. Flattening would split each of them
/// at other points, which then round to different pixels and leave tiny
/// figures.
///
/// @param[in] tolerance - how far control points may be from the line, in the
/// units of the graph
void replace_folded_curves(RawGraph &graph, double tolerance);

}  // namespace flbool
