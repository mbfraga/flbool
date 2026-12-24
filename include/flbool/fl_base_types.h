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

/// Contains operation details, including tolerances.
///
/// `m_stitch` will cause the final result to be stitched. Should almost
/// certainly be true except for debugging scenarios. Quad and Cubic beziers are
/// exploded to find intersections, these exploded sub-segments, once all
/// intersections are calculated, contiguous uninterrupted sub-segments may be
/// stitched together.
///
/// Tolerances need to be defined in a nicer way, right now any tolerance used
/// in the process of performing a boolean operator is made available. In the
/// future it would be nice to at least simplify the API.
struct BooleanOptions {

  /// Returns this with tolerances adjusted to a pixel size. This pixel size
  /// is not the snap-round size, but rather a space heuristic. A reasonable
  /// quantization unit of space.
  BooleanOptions with_pixel_tolerance(double pixel_size = 1.0) const {
    auto newOpts = *this;
    newOpts.m_snap_round_tolerance = pixel_size * .01;
    newOpts.m_simplify_tolerance = pixel_size * 0.005;   //< cubic -> quad
    newOpts.m_flatten_tolerance = pixel_size * 2.0;  //< quad -> flat
    newOpts.m_split_quad_tolerance = pixel_size * 100; //< quad split
    return newOpts;
  }

  BooleanOperator m_operator = BooleanOperator::Union;

  WindingOperator m_winding_opA = WindingOperator::NonZero;
  WindingOperator m_winding_opB = WindingOperator::NonZero;

  // Tolerances

  /// Quad -> lines, only used to find intersections. Unlike the others, this is
  /// relative to `m_snap_round_tolerance`. Much smaller values are slower, but
  /// not more accurate, as rounding moves points by up to 0.5.
  double m_flatten_tolerance = 0.1;
  double m_simplify_tolerance = 0.01;
  double m_snap_round_tolerance = 0.01;
  double m_split_quad_tolerance = 100;

  bool m_stitch = true; ///< Set to false to prevent stitching of final result
};

} // namespace flbool
