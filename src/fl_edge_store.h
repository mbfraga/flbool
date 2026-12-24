// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#pragma once

#include <cmath>
#include <optional>
#include <utility>
#include <vector>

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

/// Stores sub ranges within a time range
struct L0TimeRange {
  L0TimeRange() : m_range{0.0, 1.0} {}
  L0TimeRange(TimeRange range) : m_range(std::move(range)) {}

  [[nodiscard]] inline double t0() const { return m_range.t0; }
  [[nodiscard]] inline double t1() const { return m_range.t1; }

  TimeRange m_range;
  std::vector<TimeRange> m_sub_ranges;
};

// == CurveStore ==

/// Stores original curve with time ranges and sub-ranges that allows
/// future referencing via cookies.
struct CurveStore {
  std::optional<TimeRange> time_range_at(const IndexPair &index,
                                         const TimeRange &sub_range) const {
    if (index.m_index < 0 || size_t(index.m_index) >= m_time_ranges.size()) {
      FL_ASSERT(false);
      return {};
    }
    const auto &trc = m_time_ranges[size_t(index.m_index)];
    TimeRange tr = (index.m_sub_index >= 0 &&
                    size_t(index.m_sub_index) < trc.m_sub_ranges.size())
                       ? trc.m_sub_ranges[size_t(index.m_sub_index)]
                       : trc.m_range;

    const double origT0 = tr.t0;
    const double origT1 = tr.t1;
    tr.t0 = std::lerp(origT0, origT1, sub_range.t0);
    tr.t1 = std::lerp(origT0, origT1, sub_range.t1);

    return tr;
  }

  Curve m_curve;
  std::vector<L0TimeRange>
      m_time_ranges; ///< TODO -- consider flattening vector<vector>?
};

// == PathStore ==

/// Stores curves that compose a path such that they may be referenced via
/// cookies.
struct PathStore {
  [[nodiscard]] inline size_t size() const { return m_curves.size(); }

  void push_line(const Point &p0, const Point &p1) {
    m_curves.push_back(CurveStore{Curve{Segment{p0, p1}}, {L0TimeRange{}}});
  }

  std::vector<CurveStore> m_curves;
};

/// Structure with multiple paths and pixel sets produced for the purpose of
/// snap-rounding
struct PathStoreContainer {
  SnapRoundPixels::PixelSet m_pixels;
  std::vector<PathStore> m_store;
};

/// Builder for level1 store, populating registry of original curves, as well as
/// first level split references.
///
/// Only use during population of data, do not store.
class Level1StoreBuilder {
public:
  Level1StoreBuilder(double precision, PathStoreContainer &origs,
                     std::vector<SubSegRef> &splits)
      : m_precision(precision), m_origs(origs), m_splits(splits) {}

  void simplify_graph_to_store(int pathId, const RawGraph &graph,
                               double simplifyTolerance,
                               double splitQuadTolerance);

private:
  double m_precision;
  PathStoreContainer &m_origs;
  std::vector<SubSegRef> &m_splits;
};

class EdgeStore {
public:
  EdgeStore(PathStoreContainer &&origs, std::vector<SubSegRef> &&lvl1)
      : m_origs(std::move(origs)), m_lvl1(std::move(lvl1)) {}

  // mutators

  void add_magnet(PointI new_magnet) {
    m_origs.m_pixels.m_magnets.push_back(new_magnet);
  }

  void sort_and_prune_pixels() {
    SnapRoundPixels::sortAndPrune(m_origs.m_pixels);
  }

  /// Flattens a level 1 quad, unless it already was. Does nothing for lines.
  const SubSegRef *split_and_cache_quad_at(int splitStoreIndex,
                                           double flattenTolerance);

  // accessors

  const std::vector<SubSegRef> &level1_segments() const { return m_lvl1; }

  const SnapRoundPixels::PixelSet &pixel_set() const {
    return m_origs.m_pixels;
  }

  const CurveStore *curve_data_at(int pathId, int segmentIndex) const;

  const SubSegRef *get_split_segment_at(int splitStoreIndex) const {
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
