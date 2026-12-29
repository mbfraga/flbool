// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#pragma once

namespace flbool {

class EdgeStore;

/// Finds where the chains of both paths cross, also those of the same path, and
/// adds a magnet at each crossing. This is the first step of snap rounding, see
/// `StableSnapRound::run_partial`. Nothing is rounded or cut at the crossings
/// yet, that is up to `StableSnapRound::create_sweep_event_queue`.
///
/// Flattening all curves first would create many lines that are not close to
/// anything. So this does both at the same time:
/// 1. A sweep line from left to right finds the chains with bounds that are
///    close to each other.
/// 2. Those are halved until each piece is either a single line, or far enough
///    from the other chain. Only single lines are intersected.
/// 3. Halving leaves more pieces than needed, so they are joined again where a
///    straight line is still far enough from everything else.
///
/// Far enough means that no pixel of one chain can touch a line of the other,
/// which would then be split where the curve is not. Different paths have to be
/// further apart, as removing slivers compares the points of both sides.
///
/// Chains of the same path that meet at a vertex and leave it in opposite
/// directions can not cross anywhere else. They are only split where a point of
/// one is close to the other, or every vertex of a smooth outline would be
/// surrounded by tiny lines.
///
/// @param[in,out] edgeStore - in pixels. Gets the magnets, neither sorted nor
/// without duplicates, and the parts that replace each chain. So only call this
/// once for each store, and add the endpoints of the parts after it.
/// @param[in] flattenTolerance - for the lines that quads are flattened into,
/// in pixels, see `BooleanOptions::m_flatten_tolerance`
void find_intersections(EdgeStore &edgeStore, double flattenTolerance);

}  // namespace flbool
