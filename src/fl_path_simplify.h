// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#pragma once

#include "fl_bezier.h"
#include "fl_curve_base_types.h"
#include "fl_geometry.h"

#include <vector>

namespace flbool {

namespace priv {

inline void simplify_quad_to_monotonic(Bezier2 c,
                                       std::vector<CoordsWithT> &output,
                                       double t0 = 0.0, double t1 = 1.0,
                                       bool openEnd = false) {
  // split into monotonic curves (1, 2, or 3)

  //< -1 is considered invalid
  std::vector<double> splits;

  // Denominator for the extremum formula: p0 - 2*p1 + p2
  auto den = c.m_p0 - 2 * c.m_p1 + c.m_p2;
  // Avoid division by zero if the curve is already linear in an axis
  if (std::abs(den.x) > FL_EPSILON_FLATNESS) {
    auto tx = (c.m_p0.x - c.m_p1.x) / den.x;
    // A split is only necessary if the extremum is within the curve segment
    if (tx > 0.0f && tx < 1.0f) {
      splits.push_back(tx);
    }
  }

  if (std::abs(den.y) > FL_EPSILON_FLATNESS) {
    float ty = (c.m_p0.y - c.m_p1.y) / den.y;
    if (ty > 0.0f && ty < 1.0f) {
      splits.push_back(ty);
    }
  }

  if (!splits.empty()) {
    if (splits.size() == 2 && splits[1] < splits[0]) {
      std::swap(splits[0], splits[1]);
    }

    double tStart = 0.0;
    for (auto split : splits) {
      double tRel = (split - tStart) / (1.0 - tStart);
      auto [c1, c2] = c.split_at(tRel);

      output.push_back(
          CoordsWithT::quad_to(c1.m_p1, c1.m_p2, rescaled_t(split, t0, t1)));

      std::swap(c, c2);
    }
  }

  output.push_back(CoordsWithT::quad_to(c.m_p1, c.m_p2, t1));
}

inline Point step_vector(const Bezier3 &c) {
  const auto v1 = c.m_p1 - c.m_p0;
  const auto v2 = c.m_p2 - c.m_p1;
  const auto v3 = c.m_p3 - c.m_p2;

  return v3 - v2 - v2 - v1;
}

inline double simplify_parameter_step_cubic(const Bezier3 &c, double k,
                                            double tolerance) {
  const auto tol = k * tolerance;

  // Smallest parameter step to satisfy tolerance condition
  return std::pow((tol * tol) / length_squared(step_vector(c)), 1.0 / 6.0);
}

inline std::pair<Bezier2, Bezier2>
simplifyCubicContinuous(const Bezier3 &state) {
  auto pc1 = lerp(state.m_p0, state.m_p1, 0.75);
  auto pc2 = lerp(state.m_p3, state.m_p2, 0.75);
  auto pm = lerp(pc1, pc2, 0.5);

  return {Bezier2{state.m_p0, pc1, pm}, Bezier2{pm, pc2, state.m_p3}};
}

inline void simplify_cubic_to_monotonic(Bezier3 c, double tolerance,
                                        std::vector<CoordsWithT> &output) {
  auto t = simplify_parameter_step_cubic(c, 54, tolerance);

  double prevGT = 0.0;
  double toGT = t;

  while (t < 1) {
    auto [c1, c2] = c.split_at(t);

    auto [cc1, cc2] = simplifyCubicContinuous(c1);
    auto midGT = rescaled_t(0.5, prevGT, toGT);
    simplify_quad_to_monotonic(cc1, output, prevGT, midGT, true);
    simplify_quad_to_monotonic(cc2, output, midGT, toGT, true);

    prevGT = toGT;
    t = t / (1 - t);
    toGT = rescaled_t(t, prevGT, 1.0);
    c = c2;
  }

  toGT = 1.0;

  auto [cc1, cc2] = simplifyCubicContinuous(c);
  auto midGT = rescaled_t(0.5, prevGT, toGT);
  simplify_quad_to_monotonic(cc1, output, prevGT, midGT, false);
  simplify_quad_to_monotonic(cc2, output, midGT, toGT, false);
}

} // namespace priv

std::vector<CoordsWithT> simplify_to_monotonic(const Bezier2 &input) {
  std::vector<CoordsWithT> out;
  out.push_back(CoordsWithT::move_to(input.p0(), 0.0));
  priv::simplify_quad_to_monotonic(input, out);
  return out;
}

std::vector<CoordsWithT> simplify_to_monotonic(const Bezier3 &input,
                                               double tolerance) {
  std::vector<CoordsWithT> out;
  out.push_back(CoordsWithT::move_to(input.p0(), 0.0));
  priv::simplify_cubic_to_monotonic(input, tolerance, out);
  return out;
}

} // namespace flbool
