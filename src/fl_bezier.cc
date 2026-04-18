// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga
//
// copied/adapted from redgeometry https://github.com/redplant3d/redgeometry
// Credit to yzrmn and MIT license may apply partially or entirely

#include "fl_bezier.h"

#include <algorithm>
#include <vector>

namespace flbool {

// TODO: epsilon equals the right approach here?

namespace {
static constexpr bool kEvalWithDecasteljau =
    false; ///< Otherwise use Berenstein

/// Evaluates a polynomial P(t) at a specific value t.
double evalPoly(const std::vector<double> &poly, double t) {
  double result = 0.0;
  for (int i = static_cast<int>(poly.size()) - 1; i >= 0; --i) {
    result = result * t + poly[i]; // Horner's method
  }
  return result;
}

/// Computes the coefficients of the derivative of a polynomial.
std::vector<double> derivePoly(const std::vector<double> &poly) {
  if (poly.size() <= 1) {
    return {0.0};
  }
  std::vector<double> deriv(poly.size() - 1);
  for (size_t i = 1; i < poly.size(); ++i) {
    deriv[i - 1] = static_cast<double>(i) * poly[i];
  }
  return deriv;
}

/// Finds a single root in a monotonic interval using bisection.
/// Assumes a root exists (i.e., y0 and y1 have opposite signs).
double findRootBisection(const std::vector<double> &poly, double t0, double t1,
                         double y0, double y1, int depth) {
  // Safety check for depth, though y0*y1 <= 0 should guarantee convergence
  if (depth <= 0) {
    return (t0 + t1) / 2.0;
  }

  const double t_mid = (t0 + t1) / 2.0;
  if (t_mid == t0 || t_mid == t1) { // Reached precision limit
    return t_mid;
  }

  const double y_mid = evalPoly(poly, t_mid);

  if (y_mid == 0.0) {
    return t_mid; // Found exact root
  }

  if (y0 * y_mid < 0.0) { // Root is in [t0, t_mid]
    return findRootBisection(poly, t0, t_mid, y0, y_mid, depth - 1);
  } else { // Root is in [t_mid, t1]
    return findRootBisection(poly, t_mid, t1, y_mid, y1, depth - 1);
  }
}

/// Recursively finds all real roots of a polynomial in [t0, t1].
/// This is the core solver. It works by finding the roots of the derivative
/// to identify all monotonic sections, then checks each section for a root.
void findRootsRecursive(const std::vector<double> &poly, double t0, double t1,
                        std::vector<double> &roots, int maxDepth = 20) {
  // Stop recursion for simple cases
  if (poly.empty())
    return;
  if (poly.size() == 1) { // Constant (degree 0)
    // A non-zero constant has no roots. A zero constant is "all roots",
    // but we ignore that degenerate case.
    return;
  }
  if (poly.size() == 2) { // Linear (ax + b)
    // Root at t = -b / a
    if (poly[1] != 0.0) {
      const double t = -poly[0] / poly[1];
      if (t >= t0 && t <= t1) {
        roots.push_back(t);
      }
    }
    return;
  }

  // Get derivative polynomial and find its roots (the critical points)
  const auto deriv = derivePoly(poly);
  std::vector<double> criticalPoints;
  findRootsRecursive(deriv, t0, t1, criticalPoints,
                     maxDepth); // Recursive call

  // Add boundaries as critical points to create a full list of intervals
  criticalPoints.push_back(t0);
  criticalPoints.push_back(t1);
  std::sort(criticalPoints.begin(), criticalPoints.end());

  // Remove duplicates (can happen if root is at the boundary)
  criticalPoints.erase(
      std::unique(criticalPoints.begin(), criticalPoints.end(),
                  [](double a, double b) { return std::abs(a - b) < 1e-9; }),
      criticalPoints.end());

  // Now, test each monotonic interval [ta, tb] for a root
  for (size_t i = 0; i < criticalPoints.size() - 1; ++i) {
    const double ta = criticalPoints[i];
    const double tb = criticalPoints[i + 1];

    const double ya = evalPoly(poly, ta);
    const double yb = evalPoly(poly, tb);

    if (std::abs(ya) < 1e-9) {
      // Root is exactly at the start of the interval
      roots.push_back(ta);
    } else if (ya * yb < 0.0) {
      // Signs differ: a root exists in (ta, tb). Find it.
      roots.push_back(findRootBisection(poly, ta, tb, ya, yb, maxDepth));
    }
    // if ya * yb > 0, no root in this interval.
  }

  // Check the very last point
  if (std::abs(evalPoly(poly, criticalPoints.back())) < 1e-9) {
    roots.push_back(criticalPoints.back());
  }
}

} // namespace

std::array<Point, 3> Bezier2::coefficients() const {
  const auto v1 = m_p1 - m_p0;
  const auto v2 = m_p2 - m_p1;

  // qa = v2 - v1
  // qb = v1 + v1
  const auto qa = v2 - v1;
  const auto qb = v1 + v1;
  const auto qc = m_p0;

  return {qa, qb, qc};
}

Point Bezier2::tangent_start() const {
  if (!epsilon_equals(m_p1, m_p0)) {
    return m_p1 - m_p0;
  }
  return m_p2 - m_p1;
}

Point Bezier2::tangent_end() const {
  if (!epsilon_equals(m_p2, m_p1)) {
    return m_p2 - m_p1;
  }
  return m_p1 - m_p0;
}

Point Bezier2::derivative_at(double t) const {
  if constexpr (kEvalWithDecasteljau) {
    const auto p01 = lerp(m_p0, m_p1, t);
    const auto p12 = lerp(m_p1, m_p2, t);
    return (p12 - p01) * 2.0;
  } else {
    // It's just a lerp between the vector differences, scaled by 2
    auto d0 = m_p1 - m_p0;
    auto d1 = m_p2 - m_p1;
    return (d0 * (1.0 - t) + d1 * t) * 2.0;
  }
}

Point Bezier3::tangent_start() const {
  if (!epsilon_equals(m_p1, m_p0)) {
    return m_p1 - m_p0;
  } else if (!epsilon_equals(m_p2, m_p1)) {
    return m_p2 - m_p1;
  }
  return m_p3 - m_p2;
}

Point Bezier3::tangent_end() const {
  if (!epsilon_equals(m_p3, m_p2)) {
    return m_p3 - m_p2;
  } else if (!epsilon_equals(m_p2, m_p1)) {
    return m_p2 - m_p1;
  }
  return m_p1 - m_p0;
}

Point Bezier3::derivative_at(double t) const {
  if constexpr (kEvalWithDecasteljau) {
    const auto p01 = lerp(m_p0, m_p1, t);
    const auto p12 = lerp(m_p1, m_p2, t);
    const auto p23 = lerp(m_p2, m_p3, t);

    const auto p012 = lerp(p01, p12, t);
    const auto p123 = lerp(p12, p23, t);

    return lerp(p012, p123, t);
  } else {
    double mt = 1.0 - t;
    double mt2 = mt * mt;
    double t2 = t * t;
    return m_p0 * (mt2 * mt) + m_p1 * (3.0 * mt2 * t) + m_p2 * (3.0 * mt * t2) +
           m_p3 * (t2 * t);
  }
}

double Bezier3::closestForwardT(Point pt, double startT) const {
  // gemini generated...not validated (seems to work?)

  // 1. Get coefficients of B(t) in power basis: C3*t^3 + C2*t^2 + C1*t + C0
  const Point c3 = -1.0 * m_p0 + 3.0 * m_p1 - 3.0 * m_p2 + 1.0 * m_p3;
  const Point c2 = 3.0 * m_p0 - 6.0 * m_p1 + 3.0 * m_p2;
  const Point c1 = -3.0 * m_p0 + 3.0 * m_p1;
  const Point c0 = 1.0 * m_p0;

  // 2. Get coefficients of B'(t) in power basis: D2*t^2 + D1*t + D0
  const Point d2 = 3.0 * c3;
  const Point d1 = 2.0 * c2;
  const Point d0 = 1.0 * c1;

  // 3. Get coefficient of displacement vector V(t) = B(t) - p
  const Point v3 = c3;
  const Point v2 = c2;
  const Point v1 = c1;
  const Point v0 = c0 - pt;

  // 4. Build the quintic polynomial f(t) = B'(t) . V(t)
  // f(t) = a*t^5 + b*t^4 + c*t^3 + d*t^2 + e*t + f_const
  const double a = dot_product(d2, v3);
  const double b = dot_product(d1, v3) + dot_product(d2, v2);
  const double c =
      dot_product(d0, v3) + dot_product(d1, v2) + dot_product(d2, v1);
  const double d =
      dot_product(d0, v2) + dot_product(d1, v1) + dot_product(d2, v0);
  const double e = dot_product(d0, v1) + dot_product(d1, v0);
  const double f_const = dot_product(d0, v0);

  const std::vector<double> quinticCoeffs = {f_const, e, d, c, b, a};

  // 5. Find all real roots of the quintic in the [startT, 1] interval
  std::vector<double> candidateRoots;
  findRootsRecursive(quinticCoeffs, 0.0, 1.0, candidateRoots);

  // Always add the endpoints (t=0 and t=1) as candidates
  candidateRoots.push_back(0.0);
  candidateRoots.push_back(1.0);

  // De-duplicate roots before checking
  std::sort(candidateRoots.begin(), candidateRoots.end());
  candidateRoots.erase(
      std::unique(candidateRoots.begin(), candidateRoots.end(),
                  [](double a, double b) { return epsilon_equals(a, b); }),
      candidateRoots.end());

  // 6. Test all candidates to find the one with the minimum distance
  double best_t = -1.0;

  for (const double t : candidateRoots) {
    const Point candPt = this->value_at(t);

    const double dist_sq = length_squared_between_points(candPt, pt);

    static constexpr double kTol = 1e-8; //< pass this as an argument

    if (dist_sq < kTol && t >= startT && (best_t < 0 || t < best_t)) {
      best_t = t;
    }
  }

  return best_t;
}

} // namespace flbool
