// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#pragma once

#include <algorithm>
#include <vector>

#include "fl_geometry.h"
#include "fl_math.h"

namespace flbool {

namespace priv {

struct SimpleCompI {
  inline bool operator()(const PointI &p1, const PointI &p2) const {
    if (p1.x != p2.x) {
      return p1.x < p2.x;
    }

    return p1.y < p2.y;
  }
};

[[nodiscard]] inline bool isPin(Point snapped, Point p, double precision) {
  // Check if the input point `p` would be transformed to a pin in the output
  return epsilon_equals(snapped.x / precision, p.x) &&
         epsilon_equals(snapped.y / precision, p.y);
}

}  // namespace priv

/// Datastructure and algorithms to manage pixels in SnapRound algorithm
///
/// Magnets may overwrite pints, never the other way
namespace SnapRoundPixels {

struct PixelSet {
  std::vector<PointI> m_pins;
  std::vector<PointI> m_magnets;
};

static Point addEndpoint(Point p, double precision, bool snap, PixelSet &set) {
  // Note: `snap` demotes `p` to a magnet (useful when lines should perfectly
  // overlap but actually do not because of floating point precision)
  const auto scaled = p * precision;
  const auto snappedF = round(scaled);
  const auto snapped = PointI{int64_t(snappedF.x), int64_t(snappedF.y)};

  if (priv::isPin(snappedF, p, precision) && !snap) {
    // Snap pin to grid and return snapped
    set.m_pins.push_back(snapped);
    return snappedF;
  }

  // Snap magnet to grid and return scaled
  set.m_magnets.push_back(snapped);
  return scaled;
}

static void sortAndPrune(PixelSet &set) {
  std::sort(set.m_magnets.begin(), set.m_magnets.end(), priv::SimpleCompI{});

  set.m_magnets.erase(std::unique(set.m_magnets.begin(), set.m_magnets.end()),
                     set.m_magnets.end());

  std::sort(set.m_pins.begin(), set.m_pins.end(), priv::SimpleCompI{});
  [[maybe_unused]] auto lastUniquePin =
      std::unique(set.m_pins.begin(), set.m_pins.end());

  std::vector<PointI> newPins;
  std::set_difference(set.m_pins.begin(), lastUniquePin, set.m_magnets.begin(),
                      set.m_magnets.end(), std::back_inserter(newPins),
                      priv::SimpleCompI{});

  std::swap(set.m_pins, newPins);
}

}  // namespace SnapRoundPixels

}  // namespace flbool
