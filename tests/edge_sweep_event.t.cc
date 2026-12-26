// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#include "fl_edge_sweep_event.h"
#include "fl_stable_snap_round.h"

#include <blend2d/blend2d.h>
#include <doctest/doctest.h>

#include <random>

using namespace flbool;

TEST_CASE("[edge_sweep_event] equal segments are sorted by their source") {
  // Where curves overlap, the first event decides which one the result follows.
  // If that is arbitrary, it jumps between them and can not be stitched.
  using Event = StableSnapRound::SweepEvent;
  const Event::QueueCompare isBefore;

  for (const Segment &seg :
       {Segment({0, 0}, {10, 5}), Segment({0, 5}, {10, 0}),
        Segment({0, 0}, {10, 0}), Segment({0, 0}, {0, 10})}) {
    for (const bool reverseFirst : {false, true}) {
      for (const bool reverseSecond : {false, true}) {
        const auto first = reverseFirst ? seg.reversed() : seg;
        const auto second = reverseSecond ? seg.reversed() : seg;
        for (const bool left : {false, true}) {
          CAPTURE(reverseFirst);
          CAPTURE(reverseSecond);
          CAPTURE(left);
          // `seg` starts at its left point, so its reverse has to be flipped
          const auto a =
              Event::create_event(first, {}, 1, reverseFirst == left);
          const auto b =
              Event::create_event(second, {}, 2, reverseSecond == left);
          REQUIRE(a.m_left == b.m_left);
          REQUIRE(a.event_segment_equals(b));
          CHECK(isBefore(a, b));
          CHECK(!isBefore(b, a));
        }
      }
    }
  }
}

TEST_CASE("[edge_sweep_event] events are never before each other") {
  // Sorting reads out of bounds otherwise. Only fails with enough different
  // coordinates, and far more often if the compiler uses fused multiply-adds
  // (-mfma, or any build for arm64).
  using Event = StableSnapRound::SweepEvent;

  std::mt19937 random(1);
  auto next = [&random](int max) {
    return double(int(random() % unsigned(2 * max + 1)) - max);
  };
  // On the snap rounding grid
  auto point = [](double x, double y) { return Point(x / 100, y / 100); };

  int failures = 0;
  for (int i = 0; i < 100000; ++i) {
    const Point p(next(100000), next(100000));
    const Point d(next(300), next(300));
    if (equals(d, {0, 0})) {
      continue;
    }
    auto at = [&](unsigned steps) {
      return point(p.x + steps * d.x, p.y + steps * d.y);
    };
    const unsigned n = 1 + random() % 9;
    const unsigned m = 1 + random() % 9;

    const Segment first(at(0), at(n));
    // The same, another length, and further along the same line
    for (const Segment &second :
         {first, Segment(at(0), at(m)), Segment(at(m), at(m + n))}) {
      for (const bool reverse : {false, true}) {
        const auto a = Event::create_event(first, {}, 1, reverse);
        const auto b = Event::create_event(second, {}, 2, reverse);
        failures += Event::QueueCompare{}(a, b) && Event::QueueCompare{}(b, a);
        failures +=
            Event::StatusCompare{}(a, b) && Event::StatusCompare{}(b, a);
      }
    }
  }
  CHECK(failures == 0);
}
