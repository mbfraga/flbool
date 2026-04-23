// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the MIT license.
//
// Author: Martin B. Fraga

#include "fl_snap_round_pixels.h"

#include <doctest/doctest.h>

#include <cassert>

using namespace flbool;

static constexpr int kWC = 1;

TEST_CASE("[snaproundpixelset][all_pins] SnapRoundPixelSet all pins") {
  SnapRoundPixels::PixelSet set;

  WHEN("Adding round values") {
    for (auto i = 0; i < 10; ++i) {
      SnapRoundPixels::addEndpoint({double(i), double(i)}, 1, false, set);
    }

    REQUIRE_EQ(set.m_magnets.size(), 0);
    REQUIRE_EQ(set.m_pins.size(), 10);
  }

  WHEN("Adding with less than epsilon difference") {
    auto offset = FL_EPSILON / 10;
    for (auto i = 0; i < 10; ++i) {
      SnapRoundPixels::addEndpoint({double(i + offset), double(i + offset)}, 1,
                                   false, set);
    }

    REQUIRE_EQ(set.m_magnets.size(), 0);
    REQUIRE_EQ(set.m_pins.size(), 10);
  }

  WHEN("Adding with 0.1 offsets with 100 precision") {
    for (auto i = 0; i < 10; ++i) {
      SnapRoundPixels::addEndpoint({double(i) + 0.1, double(i) + 0.1}, 100,
                                   false, set);
    }

    REQUIRE_EQ(set.m_magnets.size(), 0);
    REQUIRE_EQ(set.m_pins.size(), 10);
  }
}

TEST_CASE("[snaproundpixelset][all_magnets] SnapRoundPixelSet all magnets") {
  SnapRoundPixels::PixelSet set;

  WHEN("Adding with 0.1 offsets with 1 precision") {
    for (auto i = 0; i < 10; ++i) {
      SnapRoundPixels::addEndpoint({double(i) + 0.1, double(i) + 0.1}, 1, false,
                                   set);
    }

    REQUIRE_EQ(set.m_magnets.size(), 10);
    REQUIRE_EQ(set.m_pins.size(), 0);
  }
}

TEST_CASE("[snaproundpixelset][test_sort] SnapRoundPixelSet test_sort") {
  SnapRoundPixels::PixelSet set;

  WHEN("Adding all pins") {
    for (auto i = 0; i < 10; ++i) {
      auto ni = 10 - i;
      SnapRoundPixels::addEndpoint({double(ni), double(ni)}, 1, false, set);
    }

    REQUIRE_EQ(set.m_magnets.size(), 0);
    REQUIRE_EQ(set.m_pins.size(), 10);

    SnapRoundPixels::sortAndPrune(set);

    REQUIRE_EQ(set.m_magnets.size(), 0);
    REQUIRE_EQ(set.m_pins.size(), 10);
  }

  WHEN("Adding all pins with duplicates") {
    for (auto i = 0; i < 10; ++i) {
      auto ni = (10 - i) % 2;
      SnapRoundPixels::addEndpoint({double(ni), double(ni)}, 1, false, set);
    }

    REQUIRE_EQ(set.m_magnets.size(), 0);
    REQUIRE_EQ(set.m_pins.size(), 10);

    SnapRoundPixels::sortAndPrune(set);

    REQUIRE_EQ(set.m_magnets.size(), 0);
    REQUIRE_EQ(set.m_pins.size(), 2);
  }

  WHEN("Adding all magnets") {
    for (auto i = 0; i < 10; ++i) {
      auto ni = 10 - i;
      SnapRoundPixels::addEndpoint({double(ni) + 0.1, double(ni) + 0.1}, 1,
                                   false, set);
    }

    REQUIRE_EQ(set.m_magnets.size(), 10);
    REQUIRE_EQ(set.m_pins.size(), 0);

    SnapRoundPixels::sortAndPrune(set);

    REQUIRE_EQ(set.m_magnets.size(), 10);
    REQUIRE_EQ(set.m_pins.size(), 0);
  }

  WHEN("Adding all magnets with duplicates") {
    for (auto i = 0; i < 10; ++i) {
      auto ni = (10 - i) % 2;
      SnapRoundPixels::addEndpoint({double(ni) + 0.1, double(ni) + 0.1}, 1,
                                   false, set);
    }

    REQUIRE_EQ(set.m_magnets.size(), 10);
    REQUIRE_EQ(set.m_pins.size(), 0);

    SnapRoundPixels::sortAndPrune(set);

    REQUIRE_EQ(set.m_magnets.size(), 2);
    REQUIRE_EQ(set.m_pins.size(), 0);
  }

  WHEN("Adding magnets and pins with full overlaps") {
    for (auto i = 0; i < 10; ++i) {
      auto ni = i;
      SnapRoundPixels::addEndpoint({double(ni) + 0, double(ni) + 0}, 1, false,
                                   set);
    }
    for (auto i = 0; i < 10; ++i) {
      auto ni = i;
      SnapRoundPixels::addEndpoint({double(ni) + 0.1, double(ni) + 0.1}, 1,
                                   false, set);
    }

    REQUIRE_EQ(set.m_magnets.size(), 10);
    REQUIRE_EQ(set.m_pins.size(), 10);

    SnapRoundPixels::sortAndPrune(set);

    REQUIRE_EQ(set.m_magnets.size(), 10);
    REQUIRE_EQ(set.m_pins.size(), 0);
  }

  WHEN("Adding magnets and pins with partial overlaps") {
    for (auto i = 0; i < 10; ++i) {
      auto ni = i;
      SnapRoundPixels::addEndpoint({double(ni) + 0, double(ni) + 0}, 1, false,
                                   set);
    }
    for (auto i = 0; i < 10; ++i) {
      auto ni = i + 5;
      SnapRoundPixels::addEndpoint({double(ni) + 0.1, double(ni) + 0.1}, 1,
                                   false, set);
    }

    REQUIRE_EQ(set.m_magnets.size(), 10);
    REQUIRE_EQ(set.m_pins.size(), 10);

    SnapRoundPixels::sortAndPrune(set);

    REQUIRE_EQ(set.m_magnets.size(), 10);
    REQUIRE_EQ(set.m_pins.size(), 5);
  }
}

/*
TEST_CASE(
    "[bench][snaproundpixelset][circles] benchmark SnapRoundPixelSet on two "
    "circles" *
    doctest::skip()) {
    BLPath p0;
    BLPath p1;

    p0.add_circle(BLCircle(5000, 5000, 3000));
    p1.add_circle(BLCircle(8000, 8000, 3000));

    auto f1 = PathTools::flattenIncremental(p0, 0.0001, 0.0001, true);
    auto f2 = PathTools::flattenIncremental(p0, 0.0001, 0.0001, true);

    auto perf = [&](double precision) {
        SnapRoundPixels::PixelSet set;
        std::vector<PointI> pins;
        std::vector<PointI> magnets;

        ankerl::nanobench::Bench().warmup(kWC).minEpochIterations(10).run(
            fmt::format("SnapRoundPixelSet two circles: precision: {}",
precision),
            [&]() {
                PathTraverser::forEachSegment(
                    f1, [&](const Segment &seg) {
                        SnapRoundPixels::addEndpoint(seg.p0(), precision,
false, set); SnapRoundPixels::addEndpoint(seg.pn(), precision, false,
                                                           set);
                    });
                PathTraverser::forEachSegment(
                    f2, [&](const Segment &seg) {
                        SnapRoundPixels::addEndpoint(seg.p0(), precision,
false, set); SnapRoundPixels::addEndpoint(seg.pn(), precision, false,
                                                           set);
                    });

                SnapRoundPixels::sortAndPrune(set);
                pins = set.m_pins;
                magnets = set.m_magnets;
            });
    };
    perf(1);
    perf(100);
    perf(1000);
}
*/
