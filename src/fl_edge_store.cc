// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#include "fl_edge_store.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numeric>
#include <span>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "fl_assert.h"
#include "fl_boolean_op_priv.h"
#include "fl_path_flatten.h"
#include "fl_path_graph_storage.h"
#include "fl_path_simplify.h"
#include "fl_vertex_index.h"

namespace flbool {

namespace priv {

/// Prevents running out of memory for huge quads. Every piece can still be
/// flattened into `FL_MAX_FLATTEN_STEPS` lines.
static constexpr int kMaxQuadSplits = 1024;

/// How far a vertex can be from a curve that is split at it, in pixels. Has to
/// allow for vertices that were rounded to a few digits. If it is too large,
/// the splits move curves that are only close to each other.
static constexpr double kMaxVertexDistance = 0.1;

/// Calls `f(part, t0, t1)` for the parts of a curve between splits. They start
/// and end at the vertices, so that both round to the same pixel.
template <typename BezierT, typename F>
static void for_each_part(const BezierT &curve,
                          std::span<const VertexIndex::Split> splits,
                          F &&f) {
  if (splits.empty()) {
    f(curve, 0.0, 1.0);
    return;
  }

  double t0 = 0.0;
  Point from = curve.p0();
  auto addPart = [&](double t1, Point to) {
    const auto part = curve.split_between(t0, t1);
    if constexpr (std::is_same_v<BezierT, Bezier3>) {
      f(BezierT{from, part.p1(), part.p2(), to}, t0, t1);
    } else {
      f(BezierT{from, part.p1(), to}, t0, t1);
    }
    t0 = t1;
    from = to;
  };
  for (const auto &[t, vertex] : splits) {
    addPart(t, vertex);
  }
  addPart(1.0, curve.pn());
}

/// Direction of a segment, per axis: -1, 0 or 1
struct Direction {
  explicit Direction(const LineOrMonoCurve &segment)
      : m_x(sign(segment.pn().x - segment.p0().x)),
        m_y(sign(segment.pn().y - segment.p0().y)) {}

  static int sign(double v) { return int(v > 0) - int(v < 0); }

  /// Adds the next segment. Returns false, without a change, if that turns
  /// back.
  bool join(const Direction &next) {
    if (m_x * next.m_x < 0 || m_y * next.m_y < 0) {
      return false;
    }
    m_x = m_x != 0 ? m_x : next.m_x;
    m_y = m_y != 0 ? m_y : next.m_y;
    return true;
  }

  int m_x;
  int m_y;
};

}  // namespace priv

void Level1StoreBuilder::simplify_graph_to_store(int pathId,
                                                 const RawGraph &graph,
                                                 double simplifyTolerance,
                                                 double splitQuadTolerance,
                                                 const VertexIndex &vertices) {
  if (pathId < 0 || size_t(pathId) >= kPathCount) {
    FL_ASSERT(false);
    return;
  }

  auto &curves = m_origs.m_curves[size_t(pathId)];
  curves.reserve(graph.mEdges.size());

  double splitTolSq = splitQuadTolerance * splitQuadTolerance;

  // However short a segment is, its endpoints may round to different pixels,
  // and then dropping it leaves a gap. So only do that if they are the same.
  auto toPixels = [this](const Point &pt) { return m_origs.to_pixels(pt); };

  auto processSimplified = [&](const std::vector<CoordsWithT> &segments,
                               int curveId) {
    if (segments.empty())
      return;

    CoordsWithT prevCoord =
        segments[0];  // Start with the first segment (usually MOVE_TO)

    for (size_t i = 1; i < segments.size(); ++i) {
      const auto &coordT = segments[i];

      // Every piece starts with a MOVE_TO
      if (coordT.m_cmd != PathCmd::QUAD_TO ||
          equals(prevCoord.pn(), coordT.pn())) {
        prevCoord = coordT;
        continue;
      }
      m_splits.push_back(
          {Bezier2(toPixels(prevCoord.pn()), coordT.c0() * m_origs.m_precision,
                   toPixels(coordT.pn())),
           {pathId, curveId, {prevCoord.m_t, coordT.m_t}}});
      prevCoord = coordT;
    }
  };

  std::vector<CoordsWithT> simplified;
  simplified.reserve(16);

  std::vector<VertexIndex::Split> splits;

  // `startT` and `endT` are the times of `c` in the original quad
  auto simplifyQuad = [&](Bezier2 c, double startT, double endT) {
    const auto bb = c.bounds();
    const auto diagLenSq =
        length_squared_between_points(bb.top_left(), bb.bottom_right());
    if (diagLenSq < splitTolSq) {
      simplify_to_monotonic(c, simplified, startT, endT);
      return;
    }

    // Clamp before the cast, huge quads do not fit in an int
    const double pieces = std::ceil(std::sqrt(diagLenSq) / splitQuadTolerance);
    const int count = pieces < priv::kMaxQuadSplits
                          ? std::max(static_cast<int>(pieces), 2)
                          : priv::kMaxQuadSplits;

    // Split what is left every time, instead of the original quad, so that the
    // end of a piece is exactly the start of the next
    double t0 = 0.0;
    for (int i = 1; i < count; ++i) {
      const double t1 = double(i) / count;
      const auto [piece, rest] = c.split_at((t1 - t0) / (1.0 - t0));
      simplify_to_monotonic(piece, simplified, std::lerp(startT, endT, t0),
                            std::lerp(startT, endT, t1));
      t0 = t1;
      c = rest;
    }
    simplify_to_monotonic(c, simplified, std::lerp(startT, endT, t0), endT);
  };

  for (EdgeId edgeId = 0; graph.mayHaveEdge(edgeId); ++edgeId) {
    if (!graph.edgeById(edgeId)) {
      continue;
    }

    const auto curve = curve_of(graph, edgeId);
    const int curveId = int(curves.size());
    curves.push_back({curve, graph.edgeDataById(edgeId).mSource});

    if (const auto *line = std::get_if<Bezier1>(&curve.data())) {
      if (!equals(line->p0(), line->pn())) {
        m_splits.push_back({Segment(toPixels(line->p0()), toPixels(line->pn())),
                            {pathId, curveId, {}}});
      }
      continue;
    }

    vertices.find_on(curve.to_cubic(),
                     priv::kMaxVertexDistance / m_origs.m_precision, splits);
    simplified.clear();
    if (const auto *quad = std::get_if<Bezier2>(&curve.data())) {
      priv::for_each_part(*quad, splits, simplifyQuad);
      processSimplified(simplified, curveId);
    } else if (const auto *cubic = std::get_if<Bezier3>(&curve.data())) {
      priv::for_each_part(
          *cubic, splits, [&](const Bezier3 &part, double t0, double t1) {
            split_to_monotonic(
                part, simplifyTolerance, t0, t1, simplified,
                [&](const MonoCubic &mono, double from, double to) {
                  if (!equals(mono.m_curve.p0(), mono.m_curve.pn())) {
                    m_splits.push_back(
                        {m_origs.add_cubic(mono, toPixels(mono.m_curve.p0()),
                                           toPixels(mono.m_curve.pn())),
                         {pathId, curveId, {from, to}}});
                  }
                },
                [&] { processSimplified(simplified, curveId); });
          });
    }
  }
}

EdgeStore::EdgeStore(PathStoreContainer &&origs, std::vector<SubSegRef> &&lvl1)
    : m_origs(std::move(origs)), m_lvl1(std::move(lvl1)) {
  for (size_t first = 0, end = 0; first < m_lvl1.size(); first = end) {
    const auto &[segment, cookie] = m_lvl1[first];
    priv::Direction direction(segment);
    for (end = first + 1; end < m_lvl1.size() && !segment.is_line(); ++end) {
      const auto &[next, nextCookie] = m_lvl1[end];
      if (nextCookie.m_path_id != cookie.m_path_id ||
          nextCookie.m_curve_index != cookie.m_curve_index ||
          !direction.join(priv::Direction(next))) {
        break;
      }
    }
    const int lineCount = segment.is_line() ? 1 : 0;
    m_pieces.push_back({segment.p0(), m_lvl1[end - 1].mSegment.pn(), int(first),
                        int(end), 0, lineCount, lineCount});
  }
  m_chain_count = m_pieces.size();

  // Halving a few curves should not have to move all of them. Both start with
  // as many as fit exactly.
  constexpr size_t kMinSpace = 64;
  m_pieces.reserve(2 * m_pieces.size() + kMinSpace);
  if (!m_origs.m_cubics.empty()) {
    m_lvl1.reserve(2 * m_lvl1.size() + kMinSpace);
    m_origs.m_cubics.reserve(2 * m_origs.m_cubics.size() + kMinSpace);
  }
}

const OriginalCurve *EdgeStore::curve_at(const PathCookie &cookie) const {
  if (cookie.m_path_id < 0 || size_t(cookie.m_path_id) >= kPathCount) {
    return nullptr;
  }
  const auto &curves = m_origs.m_curves[size_t(cookie.m_path_id)];
  if (cookie.m_curve_index < 0 ||
      size_t(cookie.m_curve_index) >= curves.size()) {
    return nullptr;
  }
  return &curves[size_t(cookie.m_curve_index)];
}

PathCookie EdgeStore::cookie_of(const Piece &piece) const {
  auto cookie = m_lvl1[size_t(piece.m_first)].mCookie;
  auto &range = cookie.m_time_range;
  if (piece.m_end - piece.m_first > 1) {
    range.t1 = m_lvl1[size_t(piece.m_end) - 1].mCookie.m_time_range.t1;
  } else if (piece.m_line_count > 1) {
    const double step = 1.0 / piece.m_line_count;
    const auto [t0, t1] = range;
    if (piece.m_first_line > 0) {
      range.t0 = std::lerp(t0, t1, piece.m_first_line * step);
    }
    if (piece.m_end_line < piece.m_line_count) {
      range.t1 = std::lerp(t0, t1, piece.m_end_line * step);
    }
  }
  return cookie;
}

void EdgeStore::create_parts() {
  m_parts.reserve(m_pieces.size());
  m_part_ranges.reserve(m_chain_count);
  for (int i = 0; i < int(m_chain_count); ++i) {
    const auto begin = m_parts.size();
    visit_pieces(i, [this](const Piece &piece, int index) {
      m_parts.push_back({piece.m_p0, piece.m_pn, index, index});
    });
    m_part_ranges.push_back({begin, m_parts.size() - begin});
  }
}

void EdgeStore::add_endpoints() {
  auto add = [this](Point pt) {
    SnapRoundPixels::addEndpoint(pt, 1.0, false, m_origs.m_pixels);
  };
  for (int i = 0; i < int(m_chain_count); ++i) {
    add(m_pieces[size_t(i)].m_p0);
    for (const auto &part : parts_of(i)) {
      add(part.m_pn);
    }
  }
}

void EdgeStore::halve_cubic(Piece &piece) {
  // Copies, as adding the halves moves them
  const auto [segment, cookie] = m_lvl1[size_t(piece.m_first)];
  const auto [curve, depth] =
      m_origs.m_cubics[size_t(segment.as_monotonic_cubic()->m_index)];

  auto cookie0 = cookie;
  auto cookie1 = cookie;
  const auto [t0, t1] = cookie.m_time_range;
  cookie0.m_time_range.t1 = cookie1.m_time_range.t0 = (t0 + t1) * 0.5;

  piece.m_first = int(m_lvl1.size());
  if (depth > 0) {
    const auto [left, right] = curve.split_at_half();
    const auto middle = m_origs.to_pixels(right.p0());
    m_lvl1.push_back(
        {m_origs.add_cubic({left, depth - 1}, piece.m_p0, middle), cookie0});
    m_lvl1.push_back(
        {m_origs.add_cubic({right, depth - 1}, middle, piece.m_pn), cookie1});
  } else {
    // Monotonic as well, see `is_control_polygon_monotonic`
    const auto [quad0, quad1] = priv::approximate_with_two_quads(curve);
    const auto middle = m_origs.to_pixels(quad1.p0());
    const double precision = m_origs.m_precision;
    m_lvl1.push_back(
        {Bezier2(piece.m_p0, quad0.p1() * precision, middle), cookie0});
    m_lvl1.push_back(
        {Bezier2(middle, quad1.p1() * precision, piece.m_pn), cookie1});
  }
  piece.m_end = int(m_lvl1.size());
}

bool EdgeStore::split_new_piece(int index, double flattenTolerance) {
  if (is_line(m_pieces[size_t(index)])) {
    return false;
  }
  if (auto &whole = m_pieces[size_t(index)];
      whole.m_end - whole.m_first == 1 &&
      m_lvl1[size_t(whole.m_first)].mSegment.as_monotonic_cubic()) {
    halve_cubic(whole);
  }
  Piece piece = m_pieces[size_t(index)];
  Piece first = piece;
  Piece second = piece;
  if (piece.m_end - piece.m_first > 1) {
    first.m_end = second.m_first = std::midpoint(piece.m_first, piece.m_end);
    first.m_pn = m_lvl1[size_t(first.m_end) - 1].mSegment.pn();
  } else {
    const auto &quad =
        *m_lvl1[size_t(piece.m_first)].mSegment.as_monotonic_quad();
    if (piece.m_line_count == 0) {
      piece.m_line_count = piece.m_end_line =
          flatten_step_count(quad, flattenTolerance);
      first = second = m_pieces[size_t(index)] = piece;
      if (is_line(piece)) {
        return false;
      }
    }
    first.m_end_line = second.m_first_line =
        std::midpoint(piece.m_first_line, piece.m_end_line);
    const double step = 1.0 / piece.m_line_count;
    first.m_pn =
        SnapRoundPixels::snapToPin(quad.value_at(first.m_end_line * step));
  }
  second.m_p0 = first.m_pn;

  m_pieces[size_t(index)].m_halves = int(m_pieces.size());
  m_pieces.push_back(first);
  m_pieces.push_back(second);
  return true;
}

}  // namespace flbool
