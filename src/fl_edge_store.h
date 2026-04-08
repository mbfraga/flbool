// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#pragma once

#include <cmath>
#include <optional>

#include "fl_assert.h"
#include "fl_bezier.h"
#include "fl_curve.h"
#include "fl_curve_base_types.h"
#include "fl_line_or_mono_quad.h"
#include "fl_snap_round_pixels.h"

namespace flbool {

namespace priv {

struct SplitSeg {
  LineOrMonoQuad mSegment;
  PathCookie mCookie;

  /// A null interval is considered to mean that the sub-segments were not
  /// generated
  IntegralInterval mInterval;
};

struct SplitStore {
  SplitStore(SnapRoundPixels::PixelSet *pixelSet, double precision)
      : m_pixels(pixelSet), m_precision(precision) {}

  size_t size() const { return m_segments.size(); }

  inline int addSegment(Point p0, Point p1, PathCookie ref, bool snap = false) {
    if (epsilon_equals(p0, p1)) {
      return -1;
    }
    p0 = SnapRoundPixels::addEndpoint(p0, m_precision, snap, *m_pixels);
    p1 = SnapRoundPixels::addEndpoint(p1, m_precision, snap, *m_pixels);

    m_segments.push_back(SplitSeg{Segment(p0, p1), std::move(ref), {}});
    return 0;
  }

  inline int addPrescaledSegment(Point p0, Point p1, PathCookie ref,
                                 bool snap = false) {
    if (epsilon_equals(p0, p1)) {
      return -1;
    }
    p0 = SnapRoundPixels::addEndpoint(p0, 1.0, snap, *m_pixels);
    p1 = SnapRoundPixels::addEndpoint(p1, 1.0, snap, *m_pixels);

    m_segments.push_back(SplitSeg{Segment(p0, p1), std::move(ref), {}});
    return 0;
  }

  inline Point addEndPoint(const Point &p, bool snap = false) {
    return SnapRoundPixels::addEndpoint(p, m_precision, snap, *m_pixels);
  }

  /// if addPixels is false, doesn't try to add endpoints to pixels -- this
  /// assumes that this was done manually with addEndPoint
  inline int addQuad(Point p0, Point p1, Point p2, PathCookie ref,
                     bool snap = false, bool addPixels = true) {
    if (epsilon_equals(p0, p2)) {
      return -1;
    }

    if (addPixels) {
      p0 = SnapRoundPixels::addEndpoint(p0, m_precision, snap, *m_pixels);
      p1 = p1 * m_precision;
      p2 = SnapRoundPixels::addEndpoint(p1, m_precision, snap, *m_pixels);
      // maybe we need to also modify p1 to keep monotonicity?
    }

    m_segments.push_back(SplitSeg{Bezier2(p0, p1, p2), std::move(ref), {}});
    return 0;
  }

  SplitSeg *splitSeg(int index) {
    if (index < 0 || size_t(index) >= m_segments.size()) {
      return nullptr;
    }
    return &m_segments[size_t(index)];
  }

  SnapRoundPixels::PixelSet *m_pixels = nullptr;
  double m_precision = 1.0;
  std::vector<SplitSeg> m_segments;
};

}  // namespace priv

// Levels:
//
// 1. Set (identifies a set--e.g., 0 or 1 for A and B)
//
// 2. vector of original curves (with full data to reconstruct)
//
// 3.

// == L0TimeRange ==

struct L0TimeRange {
  L0TimeRange() : mRange{0.0, 1.0} {}
  L0TimeRange(TimeRange range) : mRange(std::move(range)) {}

  [[nodiscard]] inline double t0() const { return mRange.t0; }
  [[nodiscard]] inline double t1() const { return mRange.t1; }

  TimeRange mRange;
  std::vector<TimeRange> mSubRanges;
};

// == CurveStore ==

struct CurveStore {
  std::optional<TimeRange> timeRangeAt(const IndexPair &index,
                                       const TimeRange &sub_range) const {
    if (index.m_index < 0 || size_t(index.m_index) >= m_time_ranges.size()) {
      FL_ASSERT(false);
      return {};
    }
    const auto trc = m_time_ranges[size_t(index.m_index)];
    if (index.m_sub_index >= 0 &&
        size_t(index.m_sub_index) >= trc.mSubRanges.size()) {
      FL_ASSERT(false);
      return {};
    }

    auto tr = index.m_sub_index >= 0 ? trc.mSubRanges[size_t(index.m_sub_index)]
                                     : trc.mRange;

    if (sub_range.t0 > 0.0) {
      tr.t0 = std::lerp(tr.t0, tr.t1, sub_range.t0);
    }
    if (sub_range.t1 < 1.0) {
      tr.t1 = std::lerp(tr.t0, tr.t1, sub_range.t1);
    }
    return tr;
  }

  Curve mCurve;
  std::vector<L0TimeRange> m_time_ranges;
};

// == PathStore ==

struct PathStore {
  [[nodiscard]] inline size_t size() const { return mCurves.size(); }

  void pushLine(const Point &p0, const Point &p1) {
    mCurves.push_back(CurveStore{Curve{Segment{p0, p1}}, {L0TimeRange{}}});
  }

  std::vector<CurveStore> mCurves;
};

struct Level1Store {
  std::vector<PathStore> mOriginalPathStore;

  SnapRoundPixels::PixelSet mPixels;
  std::vector<priv::SplitStore> mStore;
};

struct Level2Store {
  std::vector<priv::SplitStore> mStore;
};

namespace EdgeBackStore {


};

}  // namespace flbool
