// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#include "fl_edge_store.h"

#include <algorithm>
#include <cmath>
#include <utility>
#include <variant>
#include <vector>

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
  SplitStore(double precision, SnapRoundPixels::PixelSet &pixelset,
             std::vector<SubSegRef> &splitsegs)
      : m_precision(precision), m_pixels(pixelset), m_segments(splitsegs) {}

  void add_segment(const Point &p0, const Point &p1, PathCookie ref) {
    if (equals(p0, p1)) {
      return;
    }
    const auto scaled0 = addEndPoint(p0);
    const auto scaled1 = addEndPoint(p1);
    m_segments.push_back(
        SubSegRef{Segment(scaled0, scaled1), std::move(ref), {}});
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
    m_segments.push_back(SubSegRef{Bezier2(p0, p1, p2), std::move(ref), {}});
  }

  double m_precision = 1.0;
  SnapRoundPixels::PixelSet &m_pixels;
  std::vector<SubSegRef> &m_segments;
};

static SubSegRef *split_seg(std::vector<SubSegRef> &splits, int index) {
  if (index < 0 || size_t(index) >= splits.size()) {
    return nullptr;
  }
  return &splits[size_t(index)];
}

static CurveStore *mutableCurveDataAt(int pathId, int segmentIndex,
                                      PathStoreContainer &originalPathStore) {
  if (segmentIndex < 0 || pathId < 0 ||
      size_t(pathId) >= originalPathStore.m_store.size()) {
    return nullptr;
  }
  if (auto &f = originalPathStore.m_store[size_t(pathId)];
      size_t(segmentIndex) < f.size()) {
    return &f.m_curves[size_t(segmentIndex)];
  }
  return nullptr;
}

} // namespace priv

void Level1StoreBuilder::simplify_graph_to_store(int pathId,
                                                 const RawGraph &graph,
                                                 double simplifyTolerance,
                                                 double splitQuadTolerance) {
  PathStore localCache;
  localCache.m_curves.reserve(graph.mEdges.size());

  double splitTolSq = splitQuadTolerance * splitQuadTolerance;

  priv::SplitStore store(m_precision, m_origs.m_pixels, m_splits);

  auto processSimplified = [&](std::vector<CoordsWithT> &segments,
                               CurveStore &segData, int curveId) {
    if (segments.empty())
      return;

    CoordsWithT prevCoord =
        segments[0]; // Start with the first segment (usually MOVE_TO)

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

      int cookieSubIndex = int(segData.m_time_ranges.size());
      store.add_quad(quantizedStart, quantizedCtrl, quantizedEnd,
                     PathCookie{pathId, curveId, {cookieSubIndex}});

      segData.m_time_ranges.push_back(TimeRange{prevCoord.m_t, coordT.m_t});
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
    int curveId = int(localCache.size());

    switch (edgeData.mCtrl.type()) {
    case CurveCmd::LINE: {
      store.add_segment(fromNode.pt(), toNode.pt(),
                        PathCookie{pathId, curveId, {0}});
      localCache.push_line(fromNode.pt(), toNode.pt());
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
      CurveStore segData(Curve{c}, {});
      simplified.clear();

      auto diagLenSq =
          length_squared_between_points(bb.top_left(), bb.bottom_right());

      if (diagLenSq >= splitTolSq) {
        // Clamp before the cast, huge quads do not fit in an int
        const double splits = std::ceil(std::sqrt(diagLenSq) / splitQuadTolerance);
        const int splitNum = splits < priv::kMaxQuadSplits
                                 ? std::max(static_cast<int>(splits), 2)
                                 : priv::kMaxQuadSplits;

        // Split what is left every time, instead of the original quad, so that
        // the end of a piece is exactly the start of the next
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

      processSimplified(simplified, segData, curveId);
      localCache.m_curves.push_back(std::move(segData));
      break;
    }
    case CurveCmd::CUBIC: {
      auto cmds = std::get_if<Bezier3::Cmds>(&edgeData.mCtrl.m_details);
      if (!cmds) {
        FL_ASSERT(false);
        continue;
      }
      auto c = Bezier3{fromNode.pt(), cmds->m_p0, cmds->m_p1, toNode.pt()};
      CurveStore segData(Curve{c}, {});

      simplified.clear();
      simplified = simplify_to_monotonic(c, simplifyTolerance);

      processSimplified(simplified, segData, curveId);
      localCache.m_curves.push_back(std::move(segData));
      break;
    }
    default: {
      break;
    }
    }
  }

  if (size_t(pathId) >= m_origs.m_store.size()) {
    // TODO Do we ever need more than two?
    FL_ASSERT(pathId < 100, "There should be no reason for large ids.");
    m_origs.m_store.resize(size_t(pathId) + 1);
  }
  m_origs.m_store[size_t(pathId)] = std::move(localCache);
}

const CurveStore *EdgeStore::curve_data_at(int pathId, int segmentIndex) const {
  if (pathId < 0 || size_t(pathId) >= m_origs.m_store.size() ||
      segmentIndex < 0) {
    return nullptr;
  }
  if (const auto &store = m_origs.m_store[size_t(pathId)];
      size_t(segmentIndex) < store.size()) {
    return &store.m_curves[size_t(segmentIndex)];
  }
  return nullptr;
}

const SubSegRef *EdgeStore::split_and_cache_quad_at(int splitStoreIndex,
                                                    double flattenTolerance) {
  auto splitSeg = priv::split_seg(m_lvl1, splitStoreIndex);

  if (!splitSeg) {
    FL_ASSERT(false);
    return nullptr;
  }

  const auto &loq = splitSeg->mSegment;

  if (loq.is_line() || !splitSeg->mInterval.is_empty()) {
    // Nothing to do
    return splitSeg;
  }

  PathCookie cook = splitSeg->mCookie;

  auto curveData =
      priv::mutableCurveDataAt(cook.m_path_id, cook.m_curve_index, m_origs);

  if (!curveData || cook.m_split_index.m_index < 0 ||
      size_t(cook.m_split_index.m_index) >= curveData->m_time_ranges.size()) {
    FL_ASSERT(false);
    return nullptr;
  }

  auto quad = loq.as_monotonic_quad();

  auto flattened = flatten_curve_incremental(*quad, flattenTolerance);

  auto indexBefore = m_lvl2.size();

  auto &timeRange =
      curveData->m_time_ranges[size_t(cook.m_split_index.m_index)];

  // Already in pixels
  priv::SplitStore store(1.0, m_origs.m_pixels, m_lvl2);

  auto from = flattened.front().pt;
  double t0 = timeRange.t0();

  for (const auto &coord : flattened) {
    if (equals(coord.pt, from)) {
      continue;
    }
    const double t1 = std::lerp(timeRange.t0(), timeRange.t1(), coord.t);
    cook.m_split_index.m_sub_index = int(timeRange.m_sub_ranges.size());
    timeRange.m_sub_ranges.push_back(TimeRange{t0, t1});
    store.add_segment(from, coord.pt, cook);
    from = coord.pt;
    t0 = t1;
  }

  auto offset = m_lvl1.size();

  // TODO this mutation requires level 1 cache to be mutable. It may be better
  // to store this in a different location.
  splitSeg->mInterval =
      IntegralInterval{offset + indexBefore, offset + m_lvl2.size()};
  return splitSeg;
}

} // namespace flbool
