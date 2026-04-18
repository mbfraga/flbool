// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#include "fl_edge_store.h"

#include "fl_path_flatten.h"
#include "fl_path_graph_storage.h"
#include "fl_path_simplify.h"

namespace flbool {

namespace priv {

struct SplitStore {
  SplitStore(double precision, SnapRoundPixels::PixelSet &pixelset,
             std::vector<SubSegRef> &splitsegs)
      : m_precision(precision), m_pixels(pixelset), m_segments(splitsegs) {}

  size_t size() const { return m_segments.size(); }

  inline int addSegment(Point p0, Point p1, PathCookie ref, bool snap = false) {
    if (epsilon_equals(p0, p1)) {
      return -1;
    }
    p0 = SnapRoundPixels::addEndpoint(p0, m_precision, snap, m_pixels);
    p1 = SnapRoundPixels::addEndpoint(p1, m_precision, snap, m_pixels);

    m_segments.push_back(SubSegRef{Segment(p0, p1), std::move(ref), {}});
    return 0;
  }

  inline Point addEndPoint(const Point &p, bool snap = false) {
    return SnapRoundPixels::addEndpoint(p, m_precision, snap, m_pixels);
  }

  /// if addPixels is false, doesn't try to add endpoints to pixels -- this
  /// assumes that this was done manually with addEndPoint
  inline int addQuad(Point p0, Point p1, Point p2, PathCookie ref,
                     bool snap = false, bool addPixels = true) {
    if (epsilon_equals(p0, p2)) {
      return -1;
    }

    if (addPixels) {
      p0 = SnapRoundPixels::addEndpoint(p0, m_precision, snap, m_pixels);
      p1 = p1 * m_precision;
      p2 = SnapRoundPixels::addEndpoint(p1, m_precision, snap, m_pixels);
      // maybe we need to also modify p1 to keep monotonicity?
    }

    m_segments.push_back(SubSegRef{Bezier2(p0, p1, p2), std::move(ref), {}});
    return 0;
  }

  // TODO: This seems pretty pointless.
  // By the time this is being called, pixel data is irrelevant
  // Also complexity in addEndpoint doesn't do much.
  static int addPrescaledSegment(Point p0, Point p1, PathCookie ref,
                                 SnapRoundPixels::PixelSet &pixels,
                                 std::vector<SubSegRef> &segments,
                                 bool snap = false) {
    if (epsilon_equals(p0, p1)) {
      return -1;
    }
    p0 = SnapRoundPixels::addEndpoint(p0, 1.0, snap, pixels);
    p1 = SnapRoundPixels::addEndpoint(p1, 1.0, snap, pixels);

    segments.push_back(SubSegRef{Segment(p0, p1), std::move(ref), {}});
    return 0;
  }

  double m_precision = 1.0;
  SnapRoundPixels::PixelSet &m_pixels;
  std::vector<SubSegRef> &m_segments;
};

SubSegRef *split_seg(std::vector<SubSegRef> &splits, int index) {
  if (index < 0 || size_t(index) >= splits.size()) {
    return nullptr;
  }
  return &splits[size_t(index)];
}

CurveStore *mutableCurveDataAt(int pathId, int segmentIndex,
                               PathStoreContainer &originalPathStore) {
  if (segmentIndex < 0 || pathId >= originalPathStore.m_store.size()) {
    return nullptr;
  }
  if (auto &f = originalPathStore.m_store[pathId];
      size_t(segmentIndex) < f.size()) {
    return &f.mCurves[size_t(segmentIndex)];
  }
  return nullptr;
}

} // namespace priv

void Level1Store::simplifyGraphToStore(int pathId, const RawGraph &graph,
                                       double simplifyTolerance,
                                       double splitQuadTolerance) {
  PathStore localCache;
  localCache.mCurves.reserve(graph.mEdges.size());

  double splitTolSq = splitQuadTolerance * splitQuadTolerance;

  priv::SplitStore store(m_precision, m_origs.m_pixels, m_splits);

  for (size_t edgeId = 0; edgeId < graph.mEdges.size(); ++edgeId) {
    const auto &edge = graph.edgeById(edgeId);
    if (!edge) {
      continue;
    }
    const auto &edgeData = graph.edgeDataById(edgeId);

    auto fromNode = graph.nodeById(edge.mFrom);
    auto toNode = graph.nodeById(edge.mTo);
    switch (edgeData.mCtrl.m_cmd) {
    case CurveCmd::LINE: {
      int curveId = int(localCache.size());
      store.addSegment(fromNode.pt(), toNode.pt(),
                       PathCookie{pathId, curveId, {0}});
      localCache.pushLine(fromNode.pt(), toNode.pt());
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

      auto diagLenSq =
          length_squared_between_points(bb.top_left(), bb.bottom_right());

      std::vector<CoordsWithT> simplified;
      if (diagLenSq >= splitTolSq) {
        // TODO needs validation
        auto splitNum = std::max(
            int(std::ceil(std::sqrt(diagLenSq) / splitQuadTolerance)), 2);

        double t0 = 0.0;
        double tn = 1.0 / splitNum;
        for (int i = 0; i < splitNum; i++) {
          tn = double(i + 1) / splitNum;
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

      CoordsWithT prevCoord{};
      int ct = 0;
      int curveId = int(localCache.size());
      // TODO don't create a single simplified, we can jus tdo this step
      for (auto coordT : simplified) {
        coordT.m_p0 *= store.m_precision;
        coordT.m_p1 = store.addEndPoint(coordT.m_p1);
        if (ct == 0 || coordT.m_cmd != PathCmd::QUAD_TO ||
            epsilon_equals(prevCoord.pn(), coordT.pn())) {
          prevCoord = coordT;
          ct++;
          continue;
        }
        int cookieSubIndex = int(segData.m_time_ranges.size());

        store.addQuad(prevCoord.pn(), coordT.c0(), coordT.pn(),
                      PathCookie{pathId, curveId, {cookieSubIndex}}, false,
                      false);

        segData.m_time_ranges.push_back(TimeRange{prevCoord.m_t, coordT.m_t});

        prevCoord = coordT;
        ct++;
      }

      localCache.mCurves.push_back(std::move(segData));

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

      auto simplified = simplify_to_monotonic(c, simplifyTolerance);

      CoordsWithT prevCoord{};
      int ct = 0;
      int curveId = int(localCache.size());
      for (auto coordT : simplified) {
        coordT.m_p0 *= store.m_precision;
        coordT.m_p1 = store.addEndPoint(coordT.pn());
        if (ct == 0 || coordT.m_cmd != PathCmd::QUAD_TO ||
            epsilon_equals(prevCoord.pn(), coordT.pn())) {
          prevCoord = coordT;
          ct++;
          continue;
        }

        int cookieSubIndex = int(segData.m_time_ranges.size());
        store.addQuad(prevCoord.pn(), coordT.c0(), coordT.pn(),
                      PathCookie{pathId, curveId, {cookieSubIndex}}, false,
                      false);

        segData.m_time_ranges.push_back(TimeRange{prevCoord.m_t, coordT.m_t});

        prevCoord = coordT;
        ct++;
      }

      localCache.mCurves.push_back(std::move(segData));
      break;
    }
    default: {
      break;
    }
    }
  }

  m_origs.m_store.resize(pathId);
  m_origs.m_store[pathId] = std::move(localCache);
}

const CurveStore *EdgeStore::curveDataAt(int pathId, int segmentIndex) const {
  if (pathId < 0 || size_t(pathId) >= m_origs.m_store.size() ||
      segmentIndex < 0) {
    return nullptr;
  }
  if (const auto &store = m_origs.m_store[size_t(pathId)];
      size_t(segmentIndex) < store.size()) {
    return &store.mCurves[size_t(segmentIndex)];
  }
  return nullptr;
}

const SubSegRef *EdgeStore::splitAndCacheQuadAt(int splitStoreIndex,
                                                double flattenTolerance) {
  auto splitSeg = priv::split_seg(m_lvl1, splitStoreIndex);

  if (!splitSeg) {
    FL_ASSERT(false);
    return nullptr;
  }

  const auto &loq = splitSeg->mSegment;

  if (loq.is_line() || !splitSeg->mInterval.isNull()) {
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

  auto quad = loq.asMonotonicQuad();

  auto flattened = flatten_curve_incremental(*quad, flattenTolerance);

  auto indexBefore = m_lvl2.size();

  auto &timeRange =
      curveData->m_time_ranges[size_t(cook.m_split_index.m_index)];

  int ct = 0;
  auto a_p0 = quad->m_p0;
  double lastT = timeRange.t0();

  for (auto &coord : flattened) {
    coord.t = std::lerp(timeRange.t0(), timeRange.t1(), coord.t);
    if (epsilon_equals(coord.t, lastT)) {
      continue;
    }
    auto a_p1 = coord.pt;
    cook.m_split_index.m_sub_index = int(timeRange.mSubRanges.size());
    timeRange.mSubRanges.push_back(TimeRange{lastT, coord.t});
    priv::SplitStore::addPrescaledSegment(a_p0, a_p1, cook, m_origs.m_pixels,
                                          m_lvl2);
    a_p0 = a_p1;
    lastT = coord.t;
  }

  if (lastT < 1.0) {
    cook.m_split_index.m_sub_index = ct;
    priv::SplitStore::addPrescaledSegment(a_p0, quad->pn(), cook,
                                          m_origs.m_pixels, m_lvl2);
  }

  auto offset = m_lvl1.size();

  splitSeg->mInterval =
      IntegralInterval{offset + indexBefore, offset + m_lvl2.size()};
  return splitSeg;
}

} // namespace flbool
