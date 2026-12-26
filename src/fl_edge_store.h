// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "../include/flbool/fl_path_source.h"

#include "fl_curve.h"
#include "fl_curve_base_types.h"
#include "fl_line_or_mono_quad.h"
#include "fl_snap_round_pixels.h"

namespace flbool {

struct RawGraph;
class VertexIndex;

/// An operation is always between two paths
inline constexpr size_t kPathCount = 2;

/// Line or monotonic quad, along with the part of a curve that it came from
struct SubSegRef {
  LineOrMonoQuad mSegment;
  PathCookie mCookie;
};

/// Curve of a path, before it is split
struct OriginalCurve {
  Curve m_curve;
  SegmentSource m_source;
};

/// Original curves of both paths, and what they are split into. Allows to find
/// the part of a curve that a cookie refers to.
struct PathStoreContainer {
  SnapRoundPixels::PixelSet m_pixels;
  std::array<std::vector<OriginalCurve>, kPathCount> m_curves;  ///< By path id

  /// Every split of a curve, in the time of that curve
  std::vector<TimeRange> m_time_ranges;
};

/// Builder for level1 store, populating registry of original curves, as well as
/// first level split references.
///
/// Only use during population of data, do not store.
class Level1StoreBuilder {
 public:
  Level1StoreBuilder(double precision,
                     PathStoreContainer &origs,
                     std::vector<SubSegRef> &splits)
      : m_precision(precision), m_origs(origs), m_splits(splits) {}

  /// @param[in] pathId - 0 or 1. Only once for each.
  /// @param[in] vertices - where to split curves that go through them
  void simplify_graph_to_store(int pathId,
                               const RawGraph &graph,
                               double simplifyTolerance,
                               double splitQuadTolerance,
                               const VertexIndex &vertices);

 private:
  double m_precision;
  PathStoreContainer &m_origs;
  std::vector<SubSegRef> &m_splits;
};

/// Stores curves as level 1 segments: lines and monotonic quads. Quads are only
/// flattened into lines, the level 2 segments, if something is close to them.
class EdgeStore {
 public:
  EdgeStore(PathStoreContainer &&origs, std::vector<SubSegRef> &&lvl1)
      : m_origs(std::move(origs)),
        m_lvl1(std::move(lvl1)),
        m_flattened(m_lvl1.size()) {}

  // mutators

  void add_magnet(PointI new_magnet) {
    m_origs.m_pixels.m_magnets.push_back(new_magnet);
  }

  void sort_and_prune_pixels() {
    SnapRoundPixels::sortAndPrune(m_origs.m_pixels);
  }

  /// Flattens a level 1 quad, unless it already was. Does nothing for lines.
  ///
  /// This invalidates all results of `lines_at`.
  void flatten_at(size_t index, double flattenTolerance);

  // accessors

  const std::vector<SubSegRef> &level1_segments() const { return m_lvl1; }

  /// Connected lines that a level 1 segment is made of: itself if it is a line,
  /// or the flattened ones if it is a quad. Empty if that was not flattened.
  std::span<const SubSegRef> lines_at(size_t index) const;

  const SnapRoundPixels::PixelSet &pixel_set() const {
    return m_origs.m_pixels;
  }

  /// Original curve that a cookie refers to, or null if there is none
  const OriginalCurve *curve_at(const PathCookie &cookie) const;

  /// Part of the original curve that a cookie refers to
  std::optional<TimeRange> time_range_at(const PathCookie &cookie) const;

 private:
  PathStoreContainer m_origs;
  std::vector<SubSegRef> m_lvl1;
  std::vector<SubSegRef> m_lvl2;

  /// Level 2 segments of each level 1 segment. Empty if it was not flattened.
  std::vector<IntegralInterval> m_flattened;

  std::vector<CoordWithT> m_flatten_buffer;  ///< Only used by `flatten_at`
};

}  // namespace flbool
