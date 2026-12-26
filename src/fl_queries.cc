// Copyright (C) 2026 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#include "../include/flbool/fl_queries.h"

#include <algorithm>
#include <optional>
#include <variant>
#include <vector>

#include "fl_boolean_op_priv.h"
#include "fl_curve.h"
#include "fl_geometry.h"
#include "fl_path_graph_storage.h"

namespace flbool {

namespace {

Curve curveOf(const RawGraph &graph, EdgeId id) {
  const auto &details = graph.edgeDataById(id).mCtrl.m_details;
  const auto p0 = graph.nodeById(graph.edgeById(id).mFrom).pt();
  const auto pn = graph.nodeById(graph.edgeById(id).mTo).pt();
  if (const auto *quad = std::get_if<Bezier2::Cmds>(&details)) {
    return Curve::make_quad(p0, *quad, pn);
  }
  if (const auto *cubic = std::get_if<Bezier3::Cmds>(&details)) {
    return Curve::make_cubic(p0, cubic->m_p0, cubic->m_p1, pn);
  }
  return Curve::make_line(p0, pn);
}

/// Null if there are no edges
std::optional<Rect> boundsOf(const RawGraph &graph) {
  std::optional<Rect> result;
  for (EdgeId id = 0; graph.mayHaveEdge(id); ++id) {
    const auto box = curveOf(graph, id).bounds();
    if (!result) {
      result = box;
    }
    result->enclose(box.top_left());
    result->enclose(box.bottom_right());
  }
  return result;
}

}  // namespace

BooleanStatus has_area(const std::vector<const IPathSource *> &paths,
                       BooleanOptions opts,
                       bool *result) {
  if (!result) {
    return BooleanStatus::NoResult;
  }
  RawGraph a, b;
  const auto status = prepare_last_step(paths, opts, a, b);
  if (status != BooleanStatus::Ok) {
    return status;
  }

  if (opts.m_operator == BooleanOperator::Intersection) {
    const auto boundsA = boundsOf(a);
    const auto boundsB = boundsOf(b);
    if (!boundsA || !boundsB || !boundsA->intersects(*boundsB)) {
      *result = false;
      return status;
    }
  }
  auto edgeStore = create_edge_store(a, b, opts);
  *result =
      !create_result_graph(edgeStore, a, b, opts).rawGraph().mEdges.empty();
  return status;
}

}  // namespace flbool
