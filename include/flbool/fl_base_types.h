// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#pragma once

namespace flbool {

enum struct WindingOperator { NonZero, EvenOdd, Positive, Negative };

enum struct BooleanOperator {
  Union,
  Intersection,
  Exclusion,
  AWithoutB,
  BWithoutA,
};

struct BooleanOptions {
  BooleanOperator m_operator = BooleanOperator::Union;
  bool m_stitch = true;
  WindingOperator m_winding_opA = WindingOperator::NonZero;
  WindingOperator m_winding_opB = WindingOperator::NonZero;
  double m_flatten_tolerance = 0.01;
  double m_simplify_tolerance = 0.01;
  double m_snap_round_tolerance = 0.01;
  double m_split_quad_tolerance = 100;
};

} // namespace flbool
