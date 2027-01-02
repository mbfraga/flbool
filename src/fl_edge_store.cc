// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#include "fl_edge_store.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numeric>
#include <span>
#include <utility>
#include <variant>
#include <vector>

#include "fl_assert.h"
#include "fl_curve.h"
#include "fl_path_flatten.h"
#include "fl_path_graph_storage.h"
#include "fl_path_simplify.h"
#include "fl_vertex_index.h"

namespace flbool {

namespace priv {

/// Prevents running out of memory for huge quads. Every piece can still be
/// flattened into `FL_MAX_FLATTEN_STEPS` lines.
static constexpr int kMaxQuadSplits = 1024;

/// Calls `f(part, t0, t1)` for the parts of a curve between splits. They start
/// and end at the vertices, so that both round to the same pixel.
template <typename CurveT, typename F>
static void for_each_part(const CurveT &curve,
                          std::span<const VertexIndex::Split> splits,
                          F &&f) {
  if (splits.empty()) {
    f(curve, 0.0, 1.0);
    return;
  }

  double t0 = 0.0;
  Point from = curve.p0();
  auto addPart = [&](double t1, Point to) {
    f(curve.split_between(t0, t1).with_ends(from, to), t0, t1);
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

/// The same for all points that are equal, also for 0.0 and -0.0
static uint64_t hash_of(Point pt) {
  uint64_t hash = std::bit_cast<uint64_t>(pt.x + 0.0) * 0x9e3779b97f4a7c15;
  hash = (hash ^ (hash >> 32)) + std::bit_cast<uint64_t>(pt.y + 0.0);
  hash *= 0xd6e8feb86659fd93;
  return hash ^ (hash >> 32);
}

/// Whether the control points of two curve parts are so close that they are
/// the same curve. The ends have to be in the same pixels, or there would be a
/// gap to what comes before or after.
static bool are_twins(const std::array<Point, 4> &a,
                      const std::array<Point, 4> &b) {
  for (size_t i = 0; i < a.size(); ++i) {
    if (length_squared_between_points(a[i], b[i]) >
        kMaxTwinDistance * kMaxTwinDistance) {
      return false;
    }
  }
  return equals(round(a.front()), round(b.front())) &&
         equals(round(a.back()), round(b.back()));
}

/// Cubic with the same ends, tangents and middle as a conic. It only depends on
/// the shape of the conic, not on its times.
static Bezier3 cubic_like(const Conic &c) {
  const double weight = c.shape_weight();
  const double t = 4.0 / 3.0 * weight / (1.0 + weight);
  return {c.p0(), lerp(c.p0(), c.p1(), t), lerp(c.pn(), c.p1(), t), c.pn()};
}

/// Converts a time of a conic to that of the same shape with a weight of 1 at
/// both ends, given its `CurvePart::m_time_ratio`. The inverse of the ratio
/// converts it back. Keeps 0 and 1 exactly.
static double change_weights(double t, double ratio) {
  // Without the check, times of other curves would be rounded
  return ratio == 1.0 ? t : t * ratio / (t * ratio + (1.0 - t));
}

}  // namespace priv

PathCookie CurvePart::to_twin(const CurvePart &first,
                              const PathCookie &cookie) const {
  const auto &from = first.m_cookie.m_time_range;
  const auto &to = m_cookie.m_time_range;
  // Equal times have to stay equal, so that what is connected stays that way
  auto timeAt = [&](double t) {
    double part = (t - from.t0) / (from.t1 - from.t0);
    part = priv::change_weights(part, first.m_time_ratio);
    part = m_cookie.m_reverse ? 1.0 - part : part;
    part = priv::change_weights(part, 1.0 / m_time_ratio);
    return std::lerp(to.t0, to.t1, part);
  };
  auto result = cookie;
  result.m_path_id = m_cookie.m_path_id;
  result.m_curve_index = m_cookie.m_curve_index;
  result.m_time_range = {timeAt(cookie.m_time_range.t0),
                         timeAt(cookie.m_time_range.t1)};
  if (m_cookie.m_reverse) {
    std::swap(result.m_time_range.t0, result.m_time_range.t1);
  }
  return result;
}

bool Level1StoreBuilder::add_curve_part(const Curve &part,
                                        const PathCookie &cookie) {
  auto toPixels = [this](Point pt) { return m_origs.to_pixels(pt); };
  auto &parts = m_origs.m_curve_parts;
  const int index = int(parts.size());
  const auto *conic = std::get_if<Conic>(&part.data());
  const bool isConic = conic != nullptr;
  parts.push_back({cookie, m_splits.size(), m_splits.size(), index,
                   isConic ? std::sqrt(conic->m_w2) : 1.0});

  auto points = (isConic ? priv::cubic_like(*conic) : part.to_cubic()).points();
  std::ranges::transform(points, points.begin(), toPixels);
  auto reversed = points;
  std::ranges::reverse(reversed);

  const uint64_t key = priv::hash_of(round(points.front())) +
                       priv::hash_of(round(points.back()));
  const auto [begin, end] = m_first_parts.equal_range(key);
  for (auto it = begin; it != end; ++it) {
    const auto &first = it->second;
    if (first.m_is_conic != isConic) {
      continue;
    }
    const bool isSame = priv::are_twins(first.m_points, points);
    if (isSame || priv::are_twins(first.m_points, reversed)) {
      parts.back().m_cookie.m_reverse = !isSame;
      std::swap(parts.back().m_next_twin,
                parts[size_t(first.m_index)].m_next_twin);
      return false;
    }
  }
  m_first_parts.emplace(key, FirstPart{index, points, isConic});
  return true;
}

void Level1StoreBuilder::simplify_graph_to_store(int pathId,
                                                 const RawGraph &graph,
                                                 double simplifyTolerance,
                                                 double splitQuadTolerance,
                                                 const CurveSplits &splits) {
  if (pathId < 0 || size_t(pathId) >= kPathCount) {
    FL_ASSERT(false);
    return;
  }

  auto &curves = m_origs.m_curves[size_t(pathId)];
  curves.reserve(graph.mEdges.size());

  double splitTolSq = splitQuadTolerance * splitQuadTolerance;

  // One half of the tolerance for each of both approximations
  m_origs.m_conic_tolerance = 0.5 * simplifyTolerance;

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

    // Calls `addSegments(part, t0, t1)` for all parts without an earlier twin
    const bool mayHaveTwin = splits.may_have_twin(pathId, edgeId);
    auto addParts = [&](const auto &whole, auto &&addSegments) {
      priv::for_each_part(
          whole, splits.splits_of(pathId, edgeId),
          [&](const auto &part, double t0, double t1) {
            if (mayHaveTwin &&
                !add_curve_part(Curve(part), {pathId, curveId, {t0, t1}})) {
              return;
            }
            addSegments(part, t0, t1);
            if (mayHaveTwin) {
              m_origs.m_curve_parts.back().m_end = m_splits.size();
            }
          });
    };

    // Adds a `MonoCubic` or `MonoConic`
    auto addMono = [&](const auto &mono, double from, double to) {
      const Point p0 = mono.m_curve.p0();
      const Point pn = mono.m_curve.pn();
      if (!equals(p0, pn)) {
        m_splits.push_back({m_origs.add_mono(mono, toPixels(p0), toPixels(pn)),
                            {pathId, curveId, {from, to}}});
      }
    };

    auto simplifyCubic = [&](const Bezier3 &c, double tolerance, double startT,
                             double endT) {
      split_to_monotonic(c, tolerance, startT, endT, simplified, addMono,
                         [&] { processSimplified(simplified, curveId); });
    };

    if (const auto *quad = std::get_if<Bezier2>(&curve.data())) {
      addParts(*quad, [&](const Bezier2 &part, double t0, double t1) {
        simplified.clear();
        simplifyQuad(part, t0, t1);
        processSimplified(simplified, curveId);
      });
    } else if (const auto *cubic = std::get_if<Bezier3>(&curve.data())) {
      addParts(*cubic, [&](const Bezier3 &part, double t0, double t1) {
        simplifyCubic(part, simplifyTolerance, t0, t1);
      });
    } else if (const auto *conic = std::get_if<Conic>(&curve.data())) {
      const double tolerance = m_origs.m_conic_tolerance;
      addParts(*conic, [&](const Conic &part, double t0, double t1) {
        split_to_monotonic(part, tolerance, t0, t1, addMono,
                           [&](const Bezier3 &cubic, double from, double to) {
                             simplifyCubic(cubic, tolerance, from, to);
                           });
      });
    }
  }
}

EdgeStore::EdgeStore(PathStoreContainer &&origs, std::vector<SubSegRef> &&lvl1)
    : m_origs(std::move(origs)), m_lvl1(std::move(lvl1)) {
  // The next curve part with twins, or the one that `first` is in. Those that
  // are not the first one have no segments, but chains must not go on over the
  // gap that they leave.
  const auto &parts = m_origs.m_curve_parts;
  auto part = parts.begin();
  auto indexOf = [&](auto it) { return int(it - parts.begin()); };
  m_chains.reserve(m_lvl1.size());

  // Halving a few curves should not have to move all of them
  constexpr size_t kMinSpace = 64;
  m_pieces.reserve(2 * m_lvl1.size() + kMinSpace);
  if (!m_origs.m_cubics.empty() || !m_origs.m_conics.empty()) {
    m_lvl1.reserve(2 * m_lvl1.size() + kMinSpace);
    m_origs.m_cubics.reserve(2 * m_origs.m_cubics.size() + kMinSpace);
  }
  if (!m_origs.m_conics.empty()) {
    m_origs.m_conics.reserve(2 * m_origs.m_conics.size() + kMinSpace);
  }

  for (size_t first = 0, end = 0; first < m_lvl1.size(); first = end) {
    while (part != parts.end() &&
           (part->m_next_twin == indexOf(part) || part->m_end <= first)) {
      ++part;
    }
    const bool isInPart = part != parts.end() && part->m_first <= first;
    const size_t limit = part == parts.end() ? m_lvl1.size()
                         : isInPart          ? part->m_end
                                             : part->m_first;

    const auto &[segment, cookie] = m_lvl1[first];
    priv::Direction direction(segment);
    for (end = first + 1; end < limit && !segment.is_line(); ++end) {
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

    m_chains.push_back(
        {1U << unsigned(cookie.m_path_id), isInPart ? indexOf(part) : -1});
    visit_twins(int(m_chains.size()) - 1, [this](const CurvePart &,
                                                 const CurvePart &twin) {
      m_chains.back().m_paths |= 1U << unsigned(twin.m_cookie.m_path_id);
    });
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

double EdgeStore::max_deviation(const Piece &piece) const {
  if (is_line(piece)) {
    return 0.0;
  }
  // Only for rounding errors, as ends are moved to the center of their pixel
  constexpr double kMargin = 1e-6;

  if (piece.m_end - piece.m_first == 1) {
    if (const auto *quad =
            m_lvl1[size_t(piece.m_first)].mSegment.as_monotonic_quad()) {
      // Furthest in the middle. Parts of a quad only differ in their length.
      const double part = piece.m_line_count == 0
                              ? 1.0
                              : double(piece.m_end_line - piece.m_first_line) /
                                    piece.m_line_count;
      const auto bend = quad->p0() - quad->p1() * 2.0 + quad->pn();
      return 0.25 * part * part * std::sqrt(length_squared(bend)) + kMargin;
    }
  }

  // Curves stay within their control points
  const auto d = piece.m_pn - piece.m_p0;
  double furthest = 0.0;  // Times the length of the line
  auto add = [&](Point pt) {
    furthest = std::max(furthest, std::abs(cross_product(d, pt - piece.m_p0)));
  };
  for (int i = piece.m_first; i < piece.m_end; ++i) {
    const auto &segment = m_lvl1[size_t(i)].mSegment;
    add(segment.pn());
    if (const auto *quad = segment.as_monotonic_quad()) {
      add(quad->p1());
    } else if (const auto *cubic = segment.as_monotonic_cubic()) {
      const auto &curve = m_origs.m_cubics[size_t(cubic->m_index)].m_curve;
      add(curve.p1() * m_origs.m_precision);
      add(curve.p2() * m_origs.m_precision);
    } else if (const auto *conic = segment.as_monotonic_conic()) {
      const auto &curve = m_origs.m_conics[size_t(conic->m_index)].m_curve;
      add(curve.p1() * m_origs.m_precision);
    }
  }
  return furthest / std::sqrt(length_squared(d)) + kMargin;
}

void EdgeStore::create_parts() {
  m_parts.reserve(m_pieces.size());
  m_part_ranges.reserve(chain_count());
  for (int i = 0; i < int(chain_count()); ++i) {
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
  for (int i = 0; i < int(chain_count()); ++i) {
    add(m_pieces[size_t(i)].m_p0);
    for (const auto &part : parts_of(i)) {
      add(part.m_pn);
    }
  }
}

void EdgeStore::halve_conic(Piece &piece, MonoConic conic) {
  const auto &[curve, depth] = conic;
  const double tolerance = m_origs.m_conic_tolerance;
  if (const auto cubic = approximate_with_cubic(curve, tolerance, depth)) {
    // Monotonic as well, see `is_monotonic_when_halved`
    halve_cubic(piece, {*cubic, priv::cubic_depth(*cubic, tolerance)});
    return;
  }

  auto cookie0 = m_lvl1[size_t(piece.m_first)].mCookie;
  auto cookie1 = cookie0;
  const auto [t0, t1] = cookie0.m_time_range;
  cookie0.m_time_range.t1 = cookie1.m_time_range.t0 = (t0 + t1) * 0.5;
  const auto [left, right] = curve.split_at_half();
  const auto middle = m_origs.to_pixels(right.p0());
  piece.m_first = int(m_lvl1.size());
  m_lvl1.push_back(
      {m_origs.add_mono({left, depth - 1}, piece.m_p0, middle), cookie0});
  m_lvl1.push_back(
      {m_origs.add_mono({right, depth - 1}, middle, piece.m_pn), cookie1});
  piece.m_end = int(m_lvl1.size());
}

void EdgeStore::halve_cubic(Piece &piece, MonoCubic cubic) {
  const auto &[curve, depth] = cubic;
  auto cookie0 = m_lvl1[size_t(piece.m_first)].mCookie;
  auto cookie1 = cookie0;
  const auto [t0, t1] = cookie0.m_time_range;
  cookie0.m_time_range.t1 = cookie1.m_time_range.t0 = (t0 + t1) * 0.5;

  piece.m_first = int(m_lvl1.size());
  if (depth > 0) {
    const auto [left, right] = curve.split_at_half();
    const auto middle = m_origs.to_pixels(right.p0());
    m_lvl1.push_back(
        {m_origs.add_mono({left, depth - 1}, piece.m_p0, middle), cookie0});
    m_lvl1.push_back(
        {m_origs.add_mono({right, depth - 1}, middle, piece.m_pn), cookie1});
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
  if (auto &whole = m_pieces[size_t(index)]; whole.m_end - whole.m_first == 1) {
    const auto &segment = m_lvl1[size_t(whole.m_first)].mSegment;
    if (const auto *cubic = segment.as_monotonic_cubic()) {
      halve_cubic(whole, m_origs.m_cubics[size_t(cubic->m_index)]);
    } else if (const auto *conic = segment.as_monotonic_conic()) {
      halve_conic(whole, m_origs.m_conics[size_t(conic->m_index)]);
    }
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
