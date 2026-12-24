// Copyright (C) 2026 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#include "testutil_image_context.h"

#include "fl_path_graph.h"

#include <vector>

namespace testutil {

namespace priv {
static std::vector<BLRgba> kColors;

inline const BLRgba &color(size_t index) {
  if (kColors.empty()) {
    kColors.push_back(BLRgba(1.f, 0.f, 0.f, 1.f));
    kColors.push_back(BLRgba(0.f, 0.f, 1.f, 1.f));
    kColors.push_back(BLRgba(1.f, 0.f, 1.f, 1.f));
    kColors.push_back(BLRgba(0.f, 1.f, 0.f, 1.f));
    kColors.push_back(BLRgba(1.f, 1.f, 0.f, 1.f));
  }

  auto actualIndex = index % kColors.size();
  return kColors[actualIndex];
}

}  // namespace priv
void ImageContext::set_stroke_width(double sw) {
  m_ctx.set_stroke_width(sw);
}

void ImageContext::stroke_path(const BLPath &path) {
  auto c = priv::color(m_shape_ct++);
  m_ctx.save();
  m_ctx.set_stroke_style(c);
  m_ctx.stroke_path(path);
  m_ctx.restore();
}

void ImageContext::stroke_circle(BLCircle circ) {
  auto c = priv::color(m_shape_ct++);
  m_ctx.save();
  m_ctx.set_stroke_style(c);
  m_ctx.stroke_circle(circ);
  m_ctx.restore();
}

void ImageContext::draw_raw_graph(const flbool::RawGraph &g,
                                  bool drawVertices,
                                  double scale) {
  m_ctx.save();

  if (!flbool::epsilon_equals(scale, 1.0)) {
    scale = std::clamp(scale, flbool::FL_EPSILON, 20.0);
    m_ctx.scale(scale);
    m_ctx.set_stroke_transform_order(BL_STROKE_TRANSFORM_ORDER_BEFORE);
  }

  for (auto i = 0; i < g.mEdges.size(); ++i) {
    const auto &edge = g.mEdges[i];
    if (!edge.active()) {
      continue;
    }
    const auto &edgeData = g.mEdgeData[i];

    FL_ASSERT(g.mayHaveNode(edge.mFrom));
    FL_ASSERT(g.mayHaveNode(edge.mTo));

    auto fromPt = g.nodeById(edge.mFrom).mPt;
    auto toPt = g.nodeById(edge.mTo).mPt;

    switch (edgeData.mCtrl.type()) {
      case flbool::CurveCmd::LINE: {
        auto [s0, s1] = flbool::Segment(fromPt, toPt).split_at(0.5);
        m_ctx.set_stroke_style(BLRgba(0.f, 0.f, 1.f, 0.5f));
        m_ctx.stroke_line(s0.m_p0.x, s0.m_p0.y, s0.m_p1.x, s0.m_p1.y);
        m_ctx.set_stroke_style(BLRgba(1.f, 0.f, 0.f, 0.5f));
        m_ctx.stroke_line(s1.m_p0.x, s1.m_p0.y, s1.m_p1.x, s1.m_p1.y);
        break;
      }
      case flbool::CurveCmd::QUAD: {
        auto c0 = std::get<flbool::Bezier2::Cmds>(edgeData.mCtrl.m_details);
        auto [s0, s1] = flbool::Bezier2(fromPt, c0, toPt).split_at_half();
        {
          m_ctx.set_stroke_style(BLRgba(0.f, 0.f, 1.f, 0.5f));
          BLPath p;
          p.move_to(s0.p0().x, s0.p0().y);
          p.quad_to(s0.p1().x, s0.p1().y, s0.pn().x, s0.pn().y);
          m_ctx.stroke_path(p);
        }
        {
          m_ctx.set_stroke_style(BLRgba(1.f, 0.f, 0.f, 0.5f));
          BLPath p;
          p.move_to(s1.p0().x, s1.p0().y);
          p.quad_to(s1.p1().x, s1.p1().y, s1.pn().x, s1.pn().y);
          m_ctx.stroke_path(p);
        }
        break;
      }
      case flbool::CurveCmd::CUBIC: {
        auto cmds = std::get<flbool::Bezier3::Cmds>(edgeData.mCtrl.m_details);
        auto [s0, s1] =
            flbool::Bezier3(fromPt, cmds.m_p0, cmds.m_p1, toPt).split_at_half();
        {
          m_ctx.set_stroke_style(BLRgba(0.f, 0.f, 1.f, 0.5f));
          BLPath p;
          p.move_to(s0.p0().x, s0.p0().y);
          p.cubic_to(s0.p1().x, s0.p1().y, s0.p2().x, s0.p2().y, s0.pn().x,
                     s0.pn().y);
          m_ctx.stroke_path(p);
        }
        {
          m_ctx.set_stroke_style(BLRgba(1.f, 0.f, 0.f, 0.5f));
          BLPath p;
          p.move_to(s1.p0().x, s1.p0().y);
          p.cubic_to(s1.p1().x, s1.p1().y, s1.p2().x, s1.p2().y, s1.pn().x,
                     s1.pn().y);
          m_ctx.stroke_path(p);
        }
        break;
      }
      case flbool::CurveCmd::COOKIE: {
        auto [s0, s1] = flbool::Segment(fromPt, toPt).split_at(0.5);
        m_ctx.set_stroke_style(BLRgba(0.f, 1.f, 1.f, 0.5f));
        m_ctx.stroke_line(s0.m_p0.x, s0.m_p0.y, s0.m_p1.x, s0.m_p1.y);
        m_ctx.set_stroke_style(BLRgba(0.f, 1.f, 0.f, 0.5f));
        m_ctx.stroke_line(s1.m_p0.x, s1.m_p0.y, s1.m_p1.x, s1.m_p1.y);
        break;
      }
      default:
        break;
    }
  }

  m_ctx.restore();
  m_ctx.save();

  if (drawVertices) {
    m_ctx.set_fill_style(BLRgba(1.f, 0.f, 0.f, 0.5f));
    for (const auto &n : g.mNodes) {
      if (!n.active()) {
        continue;
      }

      m_ctx.fill_circle(BLCircle(n.mPt.x * scale, n.mPt.y * scale, 3));
    }
  }

  m_ctx.restore();
}

}  // namespace testutil
