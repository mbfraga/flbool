// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#include "fl_snap_round_pixels.h"

#include <doctest/doctest.h>

#include <cmath>

using namespace flbool;

TEST_CASE("[floor_to_pixel] is the same as std::floor") {
  for (const double whole : {0.0, 1.0, 2.0, 1234567.0, 1e14}) {
    for (const double offset : {0.0, 1e-9, 0.25, 0.5, 0.75}) {
      for (const double v : {whole + offset, whole - offset}) {
        CAPTURE(v);
        CHECK(floor_to_pixel(v) == std::floor(v));
        CHECK(floor_to_pixel(-v) == std::floor(-v));
      }
    }
  }
}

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
