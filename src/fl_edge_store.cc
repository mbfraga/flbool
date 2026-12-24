// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#include "fl_edge_store.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <span>
#include <utility>
#include <variant>
#include <vector>

#include "fl_assert.h"
#include "fl_path_flatten.h"
#include "fl_path_graph_storage.h"
#include "fl_path_simplify.h"

namespace flbool {

namespace priv {

/// Prevents running out of memory for huge quads. Every piece can still be
/// flattened into `FL_MAX_FLATTEN_STEPS` lines.
static constexpr int kMaxQuadSplits = 1024;

/// Adds segments along with the pixels of their endpoints.
///
/// Only drops segments whose endpoints are the same. However short they are,
/// their endpoints may round to different pixels, and then dropping them leaves
/// a gap.
struct SplitStore {
  SplitStore(double precision,
             SnapRoundPixels::PixelSet &pixelset,
             std::vector<SubSegRef> &splitsegs)
      : m_precision(precision), m_pixels(pixelset), m_segments(splitsegs) {}

  void add_segment(const Point &p0, const Point &p1, PathCookie ref) {
    if (equals(p0, p1)) {
      return;
    }
    const auto scaled0 = addEndPoint(p0);
    const auto scaled1 = addEndPoint(p1);
    m_segments.push_back(SubSegRef{Segment(scaled0, scaled1), std::move(ref)});
  }

  Point addEndPoint(const Point &p) {
    return SnapRoundPixels::addEndpoint(p, m_precision, false, m_pixels);
  }

  /// Takes points in pixels, and doesn't try to add endpoints to pixels -- this
  /// assumes that this was done manually with addEndPoint
  void add_quad(Point p0, Point p1, Point p2, PathCookie ref) {
    if (equals(p0, p2)) {
      return;
    }
    m_segments.push_back(SubSegRef{Bezier2(p0, p1, p2), std::move(ref)});
  }

  double m_precision = 1.0;
  SnapRoundPixels::PixelSet &m_pixels;
  std::vector<SubSegRef> &m_segments;
};

}  // namespace priv

void Level1StoreBuilder::simplify_graph_to_store(int pathId,
                                                 const RawGraph &graph,
                                                 double simplifyTolerance,
                                                 double splitQuadTolerance) {
  if (pathId < 0 || size_t(pathId) >= kPathCount) {
    FL_ASSERT(false);
    return;
  }

  auto &curves = m_origs.m_curves[size_t(pathId)];
  curves.reserve(graph.mEdges.size());

  double splitTolSq = splitQuadTolerance * splitQuadTolerance;

  priv::SplitStore store(m_precision, m_origs.m_pixels, m_splits);

  auto processSimplified = [&](std::vector<CoordsWithT> &segments,
                               int curveId) {
    if (segments.empty())
      return;

    CoordsWithT prevCoord =
        segments[0];  // Start with the first segment (usually MOVE_TO)

    for (size_t i = 1; i < segments.size(); ++i) {
      auto &coordT = segments[i];

      // Every piece starts with a MOVE_TO
      if (coordT.m_cmd != PathCmd::QUAD_TO ||
          equals(prevCoord.pn(), coordT.pn())) {
        prevCoord = coordT;
        continue;
      }
      // Quantize and add to store
      Point quantizedStart = prevCoord.pn() * m_precision;
      Point quantizedCtrl = coordT.c0() * m_precision;
      Point quantizedEnd = store.addEndPoint(coordT.pn());

      const int splitIndex = int(m_origs.m_time_ranges.size());
      store.add_quad(quantizedStart, quantizedCtrl, quantizedEnd,
                     PathCookie{pathId, curveId, splitIndex});

      m_origs.m_time_ranges.push_back(TimeRange{prevCoord.m_t, coordT.m_t});
      prevCoord = coordT;
    }
  };

  std::vector<CoordsWithT> simplified;
  simplified.reserve(16);

  for (size_t edgeId = 0; edgeId < graph.mEdges.size(); ++edgeId) {
    const auto &edge = graph.edgeById(edgeId);
    if (!edge) {
      continue;
    }

    const auto &edgeData = graph.edgeDataById(edgeId);
    auto fromNode = graph.nodeById(edge.mFrom);
    auto toNode = graph.nodeById(edge.mTo);
    int curveId = int(curves.size());

    switch (edgeData.mCtrl.type()) {
      case CurveCmd::LINE: {
        store.add_segment(fromNode.pt(), toNode.pt(),
                          PathCookie{pathId, curveId});
        curves.push_back(Curve{Segment{fromNode.pt(), toNode.pt()}});
        break;
      }
      case CurveCmd::QUAD: {
        auto cmds = std::get_if<Bezier2::Cmds>(&edgeData.mCtrl.m_details);
        if (!cmds) {
          FL_ASSERT(false);
          continue;
        }
        auto c = Bezier2{fromNode.pt(), *cmds, toNode.pt()};
        auto bb = c.bounds();
        curves.push_back(Curve{c});
        simplified.clear();

        auto diagLenSq =
            length_squared_between_points(bb.top_left(), bb.bottom_right());

        if (diagLenSq >= splitTolSq) {
          // Clamp before the cast, huge quads do not fit in an int
          const double splits =
              std::ceil(std::sqrt(diagLenSq) / splitQuadTolerance);
          const int splitNum = splits < priv::kMaxQuadSplits
                                   ? std::max(static_cast<int>(splits), 2)
                                   : priv::kMaxQuadSplits;

          // Split what is left every time, instead of the original quad, so
          // that the end of a piece is exactly the start of the next
          double t0 = 0.0;
          for (int i = 0; i < splitNum; i++) {
            const double tn = double(i + 1) / splitNum;
            if (tn >= 1.0) {
              auto tmp = simplify_to_monotonic(c);
              for (auto &coord : tmp) {
                coord.m_t = std::lerp(t0, tn, coord.m_t);
                simplified.push_back(coord);
              }
              break;
            }

            auto locTn = (tn - t0) / (1.0 - t0);

            auto [c1, c2] = c.split_at(locTn);
            auto tmp = simplify_to_monotonic(c1);
            for (auto &coord : tmp) {
              coord.m_t = std::lerp(t0, tn, coord.m_t);
              simplified.push_back(coord);
            }

            t0 = tn;
            c = c2;
          }
        } else {
          simplified = simplify_to_monotonic(c);
        }

        processSimplified(simplified, curveId);
        break;
      }
      case CurveCmd::CUBIC: {
        auto cmds = std::get_if<Bezier3::Cmds>(&edgeData.mCtrl.m_details);
        if (!cmds) {
          FL_ASSERT(false);
          continue;
        }
        auto c = Bezier3{fromNode.pt(), cmds->m_p0, cmds->m_p1, toNode.pt()};
        curves.push_back(Curve{c});

        simplified.clear();
        simplified = simplify_to_monotonic(c, simplifyTolerance);

        processSimplified(simplified, curveId);
        break;
      }
      default: {
        break;
      }
    }
  }
}

std::span<const SubSegRef> EdgeStore::lines_at(size_t index) const {
  if (m_lvl1[index].mSegment.is_line()) {
    return {&m_lvl1[index], 1};
  }
  const auto &interval = m_flattened[index];
  return std::span(m_lvl2).subspan(interval.start(), interval.size());
}

const Curve *EdgeStore::curve_at(const PathCookie &cookie) const {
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

std::optional<TimeRange> EdgeStore::time_range_at(
    const PathCookie &cookie) const {
  if (cookie.m_split_index < 0) {
    return cookie.m_time_range;
  }
  if (size_t(cookie.m_split_index) >= m_origs.m_time_ranges.size()) {
    FL_ASSERT(false);
    return {};
  }
  const auto [t0, t1] = m_origs.m_time_ranges[size_t(cookie.m_split_index)];
  return TimeRange{std::lerp(t0, t1, cookie.m_time_range.t0),
                   std::lerp(t0, t1, cookie.m_time_range.t1)};
}

void EdgeStore::flatten_at(size_t index, double flattenTolerance) {
  const auto &[segment, quadCookie] = m_lvl1[index];

  if (segment.is_line() || !m_flattened[index].is_empty()) {
    // Nothing to do
    return;
  }

  const auto quadRange = time_range_at(quadCookie);
  if (!quadRange) {
    return;
  }

  const auto flattened =
      flatten_curve_incremental(*segment.as_monotonic_quad(), flattenTolerance);

  const auto start = m_lvl2.size();
  PathCookie cookie = quadCookie;

  // Already in pixels
  priv::SplitStore store(1.0, m_origs.m_pixels, m_lvl2);

  auto from = flattened.front().pt;
  double t0 = quadRange->t0;

  for (const auto &coord : flattened) {
    if (equals(coord.pt, from)) {
      continue;
    }
    const double t1 = std::lerp(quadRange->t0, quadRange->t1, coord.t);
    cookie.m_split_index = int(m_origs.m_time_ranges.size());
    m_origs.m_time_ranges.push_back(TimeRange{t0, t1});
    store.add_segment(from, coord.pt, cookie);
    from = coord.pt;
    t0 = t1;
  }

  m_flattened[index] = IntegralInterval{start, m_lvl2.size()};
}

}  // namespace flbool
