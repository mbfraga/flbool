// Copyright (C) 2026 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#include <doctest/doctest.h>

#include "fl_curve.h"
#include "fl_curve_follower.h"

using namespace flbool;

namespace {

Curve moved(const Curve &curve, double y) {
  const auto c = curve.to_cubic();
  const Point by{0, y};
  return Curve::make_cubic(c.p0() + by, c.p1() + by, c.p2() + by, c.pn() + by);
}

}  // namespace

TEST_CASE("[curve_follower] pieces of the curve itself") {
  for (const auto &curve :
       {Curve::make_line({0, 0}, {100, 50}),
        Curve::make_quad({0, 0}, {50, 100}, {100, 0}),
        Curve::make_cubic({0, 0}, {10, 80}, {60, 90}, {100, 0})}) {
    const CurveFollower follower(curve, 0.1);
    for (double t = 0; t < 0.95; t += 0.1) {
      CAPTURE(t);
      const auto piece = curve.split_between(t, t + 0.1);
      CHECK(follower.follow(piece, t, true).value() ==
            doctest::Approx(t + 0.1));
      CHECK(follower.follow(piece, t + 0.1, false).value() ==
            doctest::Approx(t).epsilon(1e-6));
      // Skips a part, or goes the other way
      CHECK(!follower.follow(piece, t - 0.05, true));
      CHECK(!follower.follow(piece.reversed(), t + 0.1, true));
    }
  }
}

TEST_CASE("[curve_follower] pieces next to the curve") {
  const auto curve = Curve::make_cubic({0, 0}, {10, 80}, {60, 90}, {100, 0});
  const CurveFollower follower(curve, 0.1);
  const auto piece = curve.split_between(0.4, 0.5);
  CHECK(follower.follow(moved(piece, 0.09), 0.4, true).value() ==
        doctest::Approx(0.5).epsilon(0.01));
  CHECK(!follower.follow(moved(piece, 0.11), 0.4, true));
}

TEST_CASE("[curve_follower] the tolerance is lower for small curves") {
  const auto curve = Curve::make_line({0, 0}, {1, 0});
  const CurveFollower follower(curve, 1);
  CHECK(follower.follow(moved(curve, 0.05), 0, true));
  CHECK(!follower.follow(moved(curve, 0.2), 0, true));
}

TEST_CASE("[curve_follower] the tolerance is not lower if the ends are close") {
  const auto curve = Curve::make_cubic({0, 0}, {60, 80}, {-60, 80}, {0, 0});
  const CurveFollower follower(curve, 0.1);
  const auto piece = curve.split_between(0.2, 0.3);
  CHECK(follower.follow(moved(piece, 0.09), 0.2, true));
  CHECK(!follower.follow(moved(piece, 0.3), 0.2, true));
}

TEST_CASE("[curve_follower] a loop is not skipped") {
  // Crosses itself at about (50, 48), at times that add up to 1
  const auto curve =
      Curve::make_cubic({0, 0}, {150, 100}, {-50, 100}, {100, 0});
  const CurveFollower follower(curve, 0.1);
  const auto end = curve.split_between(0.9, 1);
  CHECK(!follower.follow(end, 0.1, true));
  CHECK(follower.is_same_place(0.5, 0.5005));
  CHECK(!follower.is_same_place(0.1, 0.9));
}
