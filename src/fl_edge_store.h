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

struct RawGraph;

/// Rich reference to a subsegment.
struct SubSegRef {
  LineOrMonoQuad mSegment; ///< Sub-segment (potentially from split)
  PathCookie mCookie;      ///< Cookie to the original curve

  /// A null interval is considered to mean that the sub-segments were not
  /// generated
  IntegralInterval mInterval;
};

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

struct PathStoreContainer {
  SnapRoundPixels::PixelSet m_pixels;
  std::vector<PathStore> m_store;
};

class Level1Store {
public:
  Level1Store(double precision, PathStoreContainer &origs,
              std::vector<SubSegRef> &splits)
      : m_precision(precision), m_origs(origs), m_splits(splits) {}

  // TODO pass opts rather than individual values that don't entirely get used
  void simplifyGraphToStore(int pathId, const RawGraph &graph,
                            double simplifyTolerance = 0.01,
                            double splitQuadTolerance = 100);

private:
  double m_precision;
  PathStoreContainer &m_origs;
  std::vector<SubSegRef> &m_splits;
};

class EdgeStore {
public:
  EdgeStore(PathStoreContainer &&origs, std::vector<SubSegRef> &&lvl1)
      : m_origs(std::move(origs)), m_lvl1(std::move(lvl1)) {}

  const std::vector<SubSegRef> &level1Segments() const { return m_lvl1; }

  const SnapRoundPixels::PixelSet &pixelSet() const { return m_origs.m_pixels; }

  const CurveStore *curveDataAt(int pathId, int segmentIndex) const;

  const SubSegRef *splitAndCacheQuadAt(int splitStoreIndex,
                                       double flattenTolerance = 0.01);

  const SubSegRef *getSplitSegmentAt(int splitStoreIndex) const {
    if (splitStoreIndex < 0) {
      return nullptr;
    }

    auto index = size_t(splitStoreIndex);

    if (index < m_lvl1.size()) {
      return &m_lvl1[index];
    }

    index -= m_lvl1.size();

    if (index < m_lvl2.size()) {
      return &m_lvl2[index];
    }
    return nullptr;
  }

private:
  PathStoreContainer m_origs;
  std::vector<SubSegRef> m_lvl1;
  std::vector<SubSegRef> m_lvl2;
};

} // namespace flbool
