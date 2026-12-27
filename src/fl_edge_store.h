// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#pragma once

#include <array>
#include <cstddef>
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

/// Original curves of both paths. Allows to find the curve that a cookie refers
/// to.
struct PathStoreContainer {
  SnapRoundPixels::PixelSet m_pixels;
  std::array<std::vector<OriginalCurve>, kPathCount> m_curves;  ///< By path id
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

/// Part of a chain, see `EdgeStore`: some of its quads, or some of the lines
/// that one of them is flattened into. Always goes from `m_p0` to `m_pn`
/// without turning back in x or y, so these are also its bounds.
struct Piece {
  Point m_p0;
  Point m_pn;

  /// Level 1 segments: from `m_first` to before `m_end`
  int m_first;
  int m_end;

  /// Lines, if there is only one level 1 segment. The end is 0 if it is not
  /// known yet how many that takes.
  int m_first_line = 0;
  int m_end_line = 0;
  int m_line_count = 0;  ///< Of the whole level 1 segment

  /// Index of the first half, the second one comes after it. -1 if this was not
  /// split.
  int m_halves = -1;
};

/// Stores curves as level 1 segments, which are lines and monotonic quads, and
/// decides how finely they are flattened.
///
/// Consecutive quads of a curve that go in the same direction are a chain, and
/// so is every line. A chain starts as a single piece, and is only split where
/// something else is close. What is left of it is replaced by a straight line,
/// however far from the curve that is: nothing is in between.
class EdgeStore {
 public:
  EdgeStore(PathStoreContainer &&origs, std::vector<SubSegRef> &&lvl1);

  // mutators

  void add_magnet(PointI new_magnet) {
    m_origs.m_pixels.m_magnets.push_back(new_magnet);
  }

  /// Adds the pixels of all points where the parts of chains start or end. Only
  /// once, after the last of them was split.
  void add_endpoints();

  void sort_and_prune_pixels() {
    SnapRoundPixels::sortAndPrune(m_origs.m_pixels);
  }

  /// Splits a piece into halves, unless it already was. Returns false if that
  /// is not possible, as it is a single line.
  ///
  /// This invalidates references to pieces.
  bool split_piece(int index, double flattenTolerance) {
    return m_pieces[size_t(index)].m_halves >= 0 ||
           split_new_piece(index, flattenTolerance);
  }

  // accessors

  const std::vector<SubSegRef> &level1_segments() const { return m_lvl1; }

  /// The first ones are the whole chains
  const std::vector<Piece> &pieces() const { return m_pieces; }
  size_t chain_count() const { return m_chain_count; }

  /// The part of a curve that a piece stands for
  PathCookie cookie_of(const Piece &piece) const;

  int path_id_of(const Piece &piece) const {
    return m_lvl1[size_t(piece.m_first)].mCookie.m_path_id;
  }

  /// Whether a piece is known to be a single line, which can not be split
  bool is_line(const Piece &piece) const {
    return piece.m_line_count > 0 && piece.m_end_line - piece.m_first_line == 1;
  }

  /// Calls `visit` for each part of a piece that was not split further, in
  /// order
  template <typename Visitor>
  void visit_parts(int index, Visitor &&visit) const {
    const auto &piece = m_pieces[size_t(index)];
    if (piece.m_halves < 0) {
      visit(piece);
      return;
    }
    visit_parts(piece.m_halves, visit);
    visit_parts(piece.m_halves + 1, visit);
  }

  const SnapRoundPixels::PixelSet &pixel_set() const {
    return m_origs.m_pixels;
  }

  /// Original curve that a cookie refers to, or null if there is none
  const OriginalCurve *curve_at(const PathCookie &cookie) const;

 private:
  bool split_new_piece(int index, double flattenTolerance);

  PathStoreContainer m_origs;
  std::vector<SubSegRef> m_lvl1;
  std::vector<Piece> m_pieces;
  size_t m_chain_count = 0;
};

}  // namespace flbool
