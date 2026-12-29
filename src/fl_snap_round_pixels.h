// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#pragma once

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <utility>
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

/// How far a scaled point can be from the center of a pixel to be a pin, in
/// pixels. Only has to allow for rounding errors.
static constexpr double kPinEpsilon = 1e-8;

/// Check if the input point would be transformed to a pin in the output
[[nodiscard]] inline bool isPin(Point snapped, Point scaled) {
  return epsilon_equals(snapped, scaled, kPinEpsilon);
}

}  // namespace priv

/// Datastructure and algorithms to manage pixels in SnapRound algorithm
///
/// Magnets may overwrite pins, never the other way
namespace SnapRoundPixels {

struct PixelSet {
  std::vector<PointI> m_pins;
  std::vector<PointI> m_magnets;
};

/// Adds a pixel, unless it was also the last one. Connected segments share an
/// endpoint, so that skips almost half of them before they have to be sorted.
inline void addPixel(PointI pixel, std::vector<PointI> &pixels) {
  if (pixels.empty() || pixels.back() != pixel) {
    pixels.push_back(pixel);
  }
}

/// Moves a point, in pixels, to the center of its pixel if that would be a pin
inline Point snapToPin(Point scaled) {
  const auto snapped = round(scaled);
  return priv::isPin(snapped, scaled) ? snapped : scaled;
}

/// Returns `p` in pixels. Its pixel has to fit in 64 bits.
inline Point addEndpoint(Point p, double precision, bool snap, PixelSet &set) {
  // Note: `snap` demotes `p` to a magnet (useful when lines should perfectly
  // overlap but actually do not because of floating point precision)
  const auto scaled = p * precision;
  const auto snappedF = round(scaled);
  const auto snapped = PointI{int64_t(snappedF.x), int64_t(snappedF.y)};

  if (!snap && priv::isPin(snappedF, scaled)) {
    // Snap pin to grid and return snapped
    addPixel(snapped, set.m_pins);
    return snappedF;
  }

  // Snap magnet to grid and return scaled
  addPixel(snapped, set.m_magnets);
  return scaled;
}

inline void sortAndPrune(PixelSet &set) {
  std::sort(set.m_magnets.begin(), set.m_magnets.end(), priv::SimpleCompI{});

  set.m_magnets.erase(std::unique(set.m_magnets.begin(), set.m_magnets.end()),
                      set.m_magnets.end());

  std::sort(set.m_pins.begin(), set.m_pins.end(), priv::SimpleCompI{});
  auto lastUniquePin = std::unique(set.m_pins.begin(), set.m_pins.end());

  std::vector<PointI> newPins;
  newPins.reserve(set.m_pins.size());
  std::set_difference(set.m_pins.begin(), lastUniquePin, set.m_magnets.begin(),
                      set.m_magnets.end(), std::back_inserter(newPins),
                      priv::SimpleCompI{});

  std::swap(set.m_pins, newPins);
}

}  // namespace SnapRoundPixels

}  // namespace flbool
