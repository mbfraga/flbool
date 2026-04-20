// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga
//
// copied/adapted from redgeometry https://github.com/redplant3d/redgeometry
// Credit to yzrmn and MIT license may apply partially or entirely

#include "fl_bezier.h"

#include <algorithm>
#include <numeric>
#include <span>
#include <vector>

namespace flbool {

// TODO: epsilon equals the right approach here?

namespace {

struct EvalResult {
  double y;
  double dy;
};

/// We are solving quintic polynomials, so no need for more than 5 roots
struct RootList {
  [[nodiscard]] std::span<const double> view() const {
    return {m_roots.data(), m_count};
  }

  void push(double r) {
    FL_ASSERT(m_count < 5, "RootList overflow");
    if (m_count < 5) {
      m_roots[m_count++] = r;
    }
  }

  std::array<double, 5> m_roots;
  size_t m_count = 0;
};

/// High-performance Horner's method evaluation
/// Returns { Value, Derivative } for Newton-Raphson
[[nodiscard]] EvalResult eval_with_deriv(std::span<const double> poly,
                                         double t) noexcept {
  double y = poly.back();
  double dy = 0;
  for (int i = static_cast<int>(poly.size()) - 2; i >= 0; --i) {
    dy = dy * t + y;
    y = y * t + poly[i];
  }
  return {y, dy};
}

/// Two Newton–Raphson steps to polish a root. Returns the refined value,
/// clamped to [t0, t1] so the caller's interval guarantee is preserved.
double polish_root(std::span<const double> poly, double t, double t0,
                   double t1) {
  for (auto i = 0; i < 3; i++) {
    auto [y, dy] = eval_with_deriv(poly, t);
    if (std::abs(dy) < 1e-14) {
      break;
    }
    t -= y / dy;
  }
  return std::clamp(t, t0, t1);
}

/// Fixed-size recursive solver
void find_roots(std::span<const double> poly, double t0, double t1,
                RootList &results) {
  const int deg = static_cast<int>(poly.size()) - 1;
  if (deg == 1) {
    if (std::abs(poly[1]) > 1e-15) {
      double r = -poly[0] / poly[1];
      if (r >= t0 && r <= t1) {
        results.push(r);
      }
    }
    return;
  }

  std::array<double, 5> derivBuf{};
  for (int i = 1; i <= deg; ++i) {
    derivBuf[i - 1] = static_cast<double>(i) * poly[i];
  }
  const std::span<const double> deriv(derivBuf.data(),
                                      static_cast<std::size_t>(deg));

  RootList critical;
  find_roots(deriv, t0, t1, critical);

  double prevT = t0;
  double prevY = eval_with_deriv(poly, t0).y;

  auto checkInterval = [&](double nextT) {
    double nextY = eval_with_deriv(poly, nextT).y;
    if (prevY * nextY <= 0.0) {
      // Root exists: Bisection to isolate, then Newton to polish
      double low = prevT;
      double high = nextT;
      constexpr int kBisectIter = 48;
      for (int j = 0; j < kBisectIter; ++j) { // Fast bisection
        double mid = std::midpoint(low, high);
        if (eval_with_deriv(poly, mid).y * prevY <= 0.0) {
          high = mid;
        } else {
          low = mid;
        }
      }
      results.push(polish_root(poly, (low + high) * 0.5, t0, t1));
    }
    prevT = nextT;
    prevY = nextY;
  };

  for (double c : critical.view()) {
    checkInterval(c);
  }

  checkInterval(t1);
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
  const auto v1 = (m_p1 - m_p0);
  const auto v2 = (m_p2 - m_p1);
  const auto v3 = (m_p3 - m_p2);
  if constexpr (kEvalWithDecasteljau) {
    const auto a = lerp(v1, v2, t);
    const auto b = lerp(v2, v3, t);
    return lerp(a, b, t) * 3.0;
  } else {
    const double mt = 1.0 - t;
    return (v1 * (mt * mt) + v2 * (2.0 * mt * t) + v3 * (t * t)) * 3.0;
  }
}

double Bezier3::closestForwardT(Point pt, double startT) const {
  // gemini generated...not validated (seems to work?)

  // I kept steps very explicit here (original was more condensed) in order
  // to follow with napkin math

  // Get coefficients of B(t) - pt in power basis
  const Point c3 = -1.0 * m_p0 + 3.0 * m_p1 - 3.0 * m_p2 + 1.0 * m_p3;
  const Point c2 = 3.0 * m_p0 - 6.0 * m_p1 + 3.0 * m_p2;
  const Point c1 = -3.0 * m_p0 + 3.0 * m_p1;
  const Point c0 = 1.0 * m_p0 - pt;

  // Build the quintic coefficients for f(t) = B'(t) · (B(t) - pt)
  // f(t) = (3*c3*t^2 + 2*c2*t + c1) · (c3*t^3 + c2*t^2 + c1*t + c0)
  const double a = dot_product(3.0 * c3, c3);
  const double b = dot_product(2.0 * c2, c3) + dot_product(3.0 * c3, c2);
  const double c = dot_product(c1, c3) + dot_product(2.0 * c2, c2) +
                   dot_product(3.0 * c3, c1);
  const double d = dot_product(c1, c2) + dot_product(2.0 * c2, c1) +
                   dot_product(3.0 * c3, c0);
  const double e = dot_product(c1, c1) + dot_product(2.0 * c2, c0);
  const double f_const = dot_product(c1, c0);

  const std::array<double, 6> quinticCoeffsBuf = {f_const, e, d, c, b, a};
  const std::span<const double> quinticCoeffs(quinticCoeffsBuf.data(),
                                              quinticCoeffsBuf.size());

  // Find all real roots of the quintic in the [startT, 1] interval
  RootList candidates;
  find_roots(quinticCoeffs, startT, 1.0, candidates);

  // Always add the endpoints (t=0 and t=1) as candidates
  candidates.push(startT);
  candidates.push(1.0);

  std::sort(candidates.m_roots.begin(), candidates.m_roots.end());

  // 6. Test all candidates to find the one with the minimum distance
  static constexpr double kTolSq = 1e-8;

  for (auto i = 0; i < candidates.m_count; ++i) {
    const double t = candidates.m_roots[i];
    if (t < startT || t > 1.0) {
      continue;
    }

    const Point candPt = this->value_at(t);

    const double dist_sq = length_squared_between_points(candPt, pt);

    if (dist_sq < kTolSq) {
      return t;
    }
  }

  return -1.0;
}

} // namespace flbool
