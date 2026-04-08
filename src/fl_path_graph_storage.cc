// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#include "fl_path_graph_storage.h"

#include "fl_curve.h"

namespace flbool {

std::optional<Curve> RawGraph::curveFor(const Node &n1, const Node &n2,
                                        const EdgeData &data) const {
  if (!n1 || !n2) {
    return {};
  }
  switch (data.mCtrl.m_cmd) {
    case CurveCmd::QUAD: {
      if (auto pt = std::get_if<Point>(&data.mCtrl.m_details)) {
        return Curve::make_quad(n1.pt(), *pt, n2.pt());
      }
      FL_ASSERT(false);
      return Curve::make_line(n1.pt(), n2.pt());
    }
    case CurveCmd::CUBIC: {
      if (auto pts = std::get_if<Bezier3::Cmds>(&data.mCtrl.m_details)) {
        return Curve::make_cubic(n1.pt(), pts->m_p0, pts->m_p1, n2.pt());
      }
      return Curve::make_line(n1.pt(), n2.pt());
    }
    default: {
      return Curve::make_line(n1.pt(), n2.pt());
    }
  }
  return {};
}

}  // namespace flbool
