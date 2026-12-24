// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#include "fl_edge_sweep_event.h"
#include "fl_stable_snap_round.h"

#include <blend2d/blend2d.h>
#include <doctest/doctest.h>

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
