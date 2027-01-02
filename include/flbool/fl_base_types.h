// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#pragma once

namespace flbool {

/// Common winding operators can be defined here
///
/// In the future a Custom one could be added to let users define
/// their own.
enum struct WindingOperator { NonZero, EvenOdd, Positive, Negative };

/// Common boolean operations that can be performed.
///
/// It would be interesting to find ways to allow custom ones somehow.
enum struct BooleanOperator {
  Union,
  Intersection,
  Exclusion,
  AWithoutB,
  BWithoutA,
};

/// Which parts of clipped lines to keep. Those on the outline are inside.
enum struct ClipSide { Inside, Outside };

/// Whether an operation succeeded, or what was wrong with its input.
enum struct BooleanStatus {
  Ok,
  NoResult,           ///< The sink for the result is null
  InvalidTolerance,   ///< See `BooleanOptions` for which values are valid
  InvalidCoordinate,  ///< NaN, infinite, or too large for the snap rounding
                      ///< grid. Or an invalid weight of a conic.
};

/// Contains operation details, including tolerances.
///
/// `m_stitch` will cause the final result to be stitched. Should almost
/// certainly be true except for debugging scenarios. Quad and Cubic beziers are
/// exploded to find intersections. Once all intersections are calculated,
/// contiguous uninterrupted sub-segments may be stitched together.
///
/// Tolerances need to be defined in a nicer way, right now any tolerance used
/// in the process of performing a boolean operator is made available. In the
/// future it would be nice to at least simplify the API.
struct BooleanOptions {
  /// Returns this with tolerances adjusted to a pixel size. This pixel size
  /// is not the snap-round size, but rather a space heuristic. A reasonable
  /// quantization unit of space. The defaults are those of a pixel size of 1.
  BooleanOptions with_pixel_tolerance(double pixel_size = 1.0) const {
    const BooleanOptions defaults;
    auto newOpts = *this;
    newOpts.m_snap_round_tolerance =
        pixel_size * defaults.m_snap_round_tolerance;
    newOpts.m_simplify_tolerance = pixel_size * defaults.m_simplify_tolerance;
    newOpts.m_split_quad_tolerance =
        pixel_size * defaults.m_split_quad_tolerance;
    // Already relative to the snap rounding
    newOpts.m_flatten_tolerance = defaults.m_flatten_tolerance;
    return newOpts;
  }

  BooleanOperator m_operator = BooleanOperator::Union;

  WindingOperator m_winding_opA = WindingOperator::NonZero;
  WindingOperator m_winding_opB = WindingOperator::NonZero;

  // Tolerances, in the units of the paths unless noted otherwise

  /// Quad -> lines, only used to find intersections. Unlike the others, this is
  /// relative to `m_snap_round_tolerance`. Smaller values are slower, but
  /// hardly more accurate, as rounding moves points by up to 0.5 per axis.
  /// Larger ones quickly get less accurate. Has to be positive.
  double m_flatten_tolerance = 0.5;

  /// Cubic -> quads, and conic -> cubics -> quads
  double m_simplify_tolerance = 0.005;

  /// Size of the grid that points are rounded to while finding intersections.
  /// The corners of a stitched result are then moved to where they are on the
  /// original curves, by up to twice this, or 100 times where the two paths
  /// cross at a small angle. Has to be finite, and at least 1e-150.
  double m_snap_round_tolerance = 0.01;

  /// Longer quads are split before finding intersections
  double m_split_quad_tolerance = 100;

  bool m_stitch = true;  ///< Set to false to prevent stitching of final result

  /// Removes regions and gaps between the two paths that are thinner than 4
  /// times `m_snap_round_tolerance`, or than 1/16 of the size of a figure they
  /// come from if that is less. They are usually left over from outlines that
  /// almost overlap, but real ones are lost too: thin overlaps of an
  /// intersection, thin rims of a difference or exclusion, and thin gaps of any
  /// operation. A union never loses regions. Only if `m_stitch` is set.
  bool m_remove_slivers = true;
};

}  // namespace flbool
