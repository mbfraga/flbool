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
  std::vector<PointI> mPins;
  std::vector<PointI> mMagnets;
};

static Point addEndpoint(Point p, double precision, bool snap, PixelSet &set) {
  // Note: `snap` demotes `p` to a magnet (useful when lines should perfectly
  // overlap but actually do not because of floating point precision)
  const auto scaled = p * precision;
  const auto snappedF = round(scaled);
  const auto snapped = PointI{int64_t(snappedF.x), int64_t(snappedF.y)};

  if (priv::isPin(snappedF, p, precision) && !snap) {
    // Snap pin to grid and return snapped
    set.mPins.push_back(snapped);
    return snappedF;
  }

  // Snap magnet to grid and return scaled
  set.mMagnets.push_back(snapped);
  return scaled;
}

static void sortAndPrune(PixelSet &set) {
  std::sort(set.mMagnets.begin(), set.mMagnets.end(), priv::SimpleCompI{});

  set.mMagnets.erase(std::unique(set.mMagnets.begin(), set.mMagnets.end()),
                     set.mMagnets.end());

  std::sort(set.mPins.begin(), set.mPins.end(), priv::SimpleCompI{});
  [[maybe_unused]] auto lastUniquePin =
      std::unique(set.mPins.begin(), set.mPins.end());

  std::vector<PointI> newPins;
  std::set_difference(set.mPins.begin(), lastUniquePin, set.mMagnets.begin(),
                      set.mMagnets.end(), std::back_inserter(newPins),
                      priv::SimpleCompI{});

  std::swap(set.mPins, newPins);
}

}  // namespace SnapRoundPixels

}  // namespace flbool
