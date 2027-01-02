// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <unordered_map>
#include <vector>

#include "../include/flbool/fl_path_source.h"

#include "fl_curve.h"
#include "fl_curve_base_types.h"
#include "fl_line_or_mono_curve.h"
#include "fl_path_simplify.h"
#include "fl_snap_round_pixels.h"

namespace flbool {

struct RawGraph;
class CurveSplits;

/// Line or monotonic curve, along with the part of a curve that it came from
struct SubSegRef {
  LineOrMonoCurve mSegment;
  PathCookie mCookie;
};

/// Curve of a path, before it is split
struct OriginalCurve {
  Curve m_curve;
  SegmentSource m_source;
};

/// Part of a curve between vertices that are on it, or all of it if there are
/// none. May have twins: parts of the same or the other path that are the same
/// curve, up to rounding.
///
/// Two parts are twins if, as cubics in pixels, and with one of them reversed
/// if they go in opposite directions:
/// - their ends round to the same pixels, as there would be a gap otherwise
/// - each control point is at most `kMaxTwinDistance` away from its counterpart
///
/// Conics are only twins of other conics. They are compared as the cubics that
/// are closest to their shape, so their times can be different.
///
/// Parts are only compared to the first one of each group of twins, so two
/// later ones can be up to twice as far apart. Lines never have a `CurvePart`.
///
/// Only the first one has level 1 segments, so that a curve that is shared is
/// flattened once, instead of into lines that almost overlap. Its edges count
/// for all of its twins.
struct CurvePart {
  /// The same part of this one as `cookie` is of `first`
  [[nodiscard]] PathCookie to_twin(const CurvePart &first,
                                   const PathCookie &cookie) const;

  PathCookie m_cookie;  ///< Reversed if it has the direction opposite to the
                        ///< first one

  /// Level 1 segments: from `m_first` to before `m_end`. None if this is not
  /// the first one.
  size_t m_first;
  size_t m_end;

  /// Index of the next twin. These form a ring: the last one leads back to the
  /// first, and a part without twins to itself. The order is arbitrary.
  int m_next_twin;

  /// Square root of the weight at the end of a conic, 1 for other curves. Twins
  /// have the same shape, but other weights and so other times.
  double m_time_ratio;
};

/// Original curves of both paths. Allows to find the curve that a cookie refers
/// to.
struct PathStoreContainer {
  SnapRoundPixels::PixelSet m_pixels;
  std::array<std::vector<OriginalCurve>, kPathCount> m_curves;  ///< By path id

  /// Parts of cubics that `MonoCubicRef` refers to. Not in pixels.
  std::vector<MonoCubic> m_cubics;

  /// The same for conics and `MonoConicRef`
  std::vector<MonoConic> m_conics;

  /// How far a cubic can be from a conic, and quads from that cubic
  double m_conic_tolerance = 0.0;

  /// Only of curves that may have a twin, in the order of their segments
  std::vector<CurvePart> m_curve_parts;
  double m_precision = 1.0;  ///< Pixels per unit

  [[nodiscard]] Point to_pixels(const Point &pt) const {
    return SnapRoundPixels::snapToPin(pt * m_precision);
  }

  /// Stores a cubic. `p0` and `pn` are its ends, in pixels.
  MonoCubicRef add_mono(const MonoCubic &cubic, Point p0, Point pn) {
    m_cubics.push_back(cubic);
    return {p0, pn, int(m_cubics.size()) - 1};
  }

  /// The same for a conic
  MonoConicRef add_mono(const MonoConic &conic, Point p0, Point pn) {
    m_conics.push_back(conic);
    return {p0, pn, int(m_conics.size()) - 1};
  }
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
      : m_origs(origs), m_splits(splits) {
    m_origs.m_precision = precision;
  }

  /// @param[in] pathId - 0 or 1. Only once for each.
  void simplify_graph_to_store(int pathId,
                               const RawGraph &graph,
                               double simplifyTolerance,
                               double splitQuadTolerance,
                               const CurveSplits &splits);

 private:
  /// Always adds a `CurvePart`, without segments so far. Returns whether it
  /// needs any: not if it is a twin of an earlier one, which it is linked to.
  ///
  /// Twins are added too, as their curve has to be known later, and as they
  /// mark the gap that they leave between the segments of their own curve.
  bool add_curve_part(const Curve &part, const PathCookie &cookie);

  /// First one of a group of twins, or a part that has none so far
  struct FirstPart {
    int m_index;                    ///< Of the `CurvePart`
    std::array<Point, 4> m_points;  ///< As a cubic, in pixels
    bool m_is_conic;
  };

  /// First curve parts by a hash of the pixels of their ends, which is the same
  /// for both directions. Finds the parts that a new one may be a twin of.
  ///
  /// Parts with the same key are not always twins: different curves can have
  /// the same ends, so the control points still have to be compared.
  std::unordered_multimap<uint64_t, FirstPart> m_first_parts;
  PathStoreContainer &m_origs;
  std::vector<SubSegRef> &m_splits;
};

/// Part of a chain, see `EdgeStore`: some of its curves, or some of the lines
/// that a quad is flattened into. Always goes from `m_p0` to `m_pn`
/// without turning back in x or y, so these are also its bounds.
struct Piece {
  Point m_p0;
  Point m_pn;

  /// Level 1 segments: from `m_first` to before `m_end`
  int m_first;
  int m_end;

  /// Lines, if there is only one level 1 segment and it is not a cubic or
  /// conic. The end is 0 if it is not known yet how many that takes.
  int m_first_line = 0;
  int m_end_line = 0;
  int m_line_count = 0;  ///< Of the whole level 1 segment

  /// Index of the first half, the second one comes after it. -1 if this was not
  /// split.
  int m_halves = -1;
};

/// Straight line that replaces consecutive pieces of a chain
struct Part {
  Point m_p0;
  Point m_pn;
  int m_first_piece;
  int m_last_piece;
};

/// Stores curves as level 1 segments, which are lines and monotonic curves, and
/// decides how finely they are flattened. Conics are replaced by cubics first,
/// and those by quads.
///
/// Consecutive parts of a curve that go in the same direction are a chain, and
/// so is every line. A chain starts as a single piece, and is only split where
/// something else is close. What is left of it is replaced by a straight line,
/// however far from the curve that is: nothing is in between.
///
/// A chain is either within a `CurvePart` that has twins, or outside of all of
/// them.
class EdgeStore {
 public:
  EdgeStore(PathStoreContainer &&origs, std::vector<SubSegRef> &&lvl1);

  // mutators

  void add_magnet(PointI new_magnet) {
    m_origs.m_pixels.m_magnets.push_back(new_magnet);
  }

  /// Creates the parts of all chains: one for each piece that was not split
  /// further. Only once, after the last of them was split.
  void create_parts();

  /// Only keeps the first parts of a chain, after some of them were joined
  void truncate_parts(int chain, size_t count) {
    m_part_ranges[size_t(chain)].m_count = count;
  }

  /// Adds the pixels of all points where parts start or end. Only once.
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

  /// Halves of cubics and conics are added at the end, once they are split
  const std::vector<SubSegRef> &level1_segments() const { return m_lvl1; }

  /// The first ones are the whole chains
  const std::vector<Piece> &pieces() const { return m_pieces; }
  size_t chain_count() const { return m_chains.size(); }

  /// The part of a curve that a piece stands for
  PathCookie cookie_of(const Piece &piece) const;

  /// The part of a curve that a line stands for
  PathCookie cookie_of(const Part &part) const {
    auto cookie = cookie_of(m_pieces[size_t(part.m_first_piece)]);
    if (part.m_first_piece != part.m_last_piece) {
      cookie.m_time_range.t1 =
          cookie_of(m_pieces[size_t(part.m_last_piece)]).m_time_range.t1;
    }
    return cookie;
  }

  /// What a chain is replaced by, in order. Only after `create_parts`.
  std::span<const Part> parts_of(int chain) const {
    const auto &[begin, count] = m_part_ranges[size_t(chain)];
    return std::span(m_parts).subspan(begin, count);
  }
  std::span<Part> parts_of(int chain) {
    const auto &[begin, count] = m_part_ranges[size_t(chain)];
    return std::span(m_parts).subspan(begin, count);
  }

  /// Bit for each path that has the curve of a chain
  unsigned paths_of(int chain) const { return m_chains[size_t(chain)].m_paths; }

  /// Calls `visit(first, twin)` for each twin of the `CurvePart` that a chain
  /// belongs to
  template <typename Visitor>
  void visit_twins(int chain, Visitor &&visit) const {
    const auto &parts = m_origs.m_curve_parts;
    const int first = m_chains[size_t(chain)].m_curve_part;
    if (first < 0) {
      return;
    }
    for (int i = parts[size_t(first)].m_next_twin; i != first;
         i = parts[size_t(i)].m_next_twin) {
      visit(parts[size_t(first)], parts[size_t(i)]);
    }
  }

  /// Whether a piece is known to be a single line, which can not be split
  bool is_line(const Piece &piece) const {
    return piece.m_line_count > 0 && piece.m_end_line - piece.m_first_line == 1;
  }

  /// How far a piece can be from the straight line between its ends, in pixels.
  /// Not exact, but never too small.
  double max_deviation(const Piece &piece) const;

  /// Calls `visit(piece, index)` for each piece within another one that was not
  /// split further, in order
  template <typename Visitor>
  void visit_pieces(int index, Visitor &&visit) const {
    const auto &piece = m_pieces[size_t(index)];
    if (piece.m_halves < 0) {
      visit(piece, index);
      return;
    }
    visit_pieces(piece.m_halves, visit);
    visit_pieces(piece.m_halves + 1, visit);
  }

  const SnapRoundPixels::PixelSet &pixel_set() const {
    return m_origs.m_pixels;
  }

  /// Original curve that a cookie refers to, or null if there is none
  const OriginalCurve *curve_at(const PathCookie &cookie) const;

 private:
  bool split_new_piece(int index, double flattenTolerance);

  /// Makes a piece that is a single cubic refer to two halves of it instead:
  /// either cubics, or quads if those are close enough. Takes a copy, as adding
  /// the halves moves the stored one.
  void halve_cubic(Piece &piece, MonoCubic cubic);

  /// The same for a conic. The halves are conics, or those of a cubic if that
  /// is close enough.
  void halve_conic(Piece &piece, MonoConic conic);

  PathStoreContainer m_origs;
  std::vector<SubSegRef> m_lvl1;
  std::vector<Piece> m_pieces;

  struct Chain {
    unsigned m_paths;
    int m_curve_part;  ///< Index of the first one if it has twins, or -1
  };
  std::vector<Chain> m_chains;

  struct PartRange {
    size_t m_begin;
    size_t m_count;
  };
  std::vector<Part> m_parts;
  std::vector<PartRange> m_part_ranges;  ///< By chain
};

}  // namespace flbool
