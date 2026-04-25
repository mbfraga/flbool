// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the MIT license.
//
// Author: Martin B. Fraga

#include "fl_boolean_op_priv.h"
#include "fl_edge_store.h"
#include "fl_path_graph.h"
#include "testutil_image_context.h"
#include "testutil_path_graph_utils.h"

#include <blend2d/blend2d.h>
#include <doctest/doctest.h>
#include <fmt/format.h>

using namespace flbool;

inline RawGraph rectGraph(BLRect rect) {
  RawGraph out;
  {
    BLPath path;
    path.add_rect(rect);
    testutil::PathGraphUtils::add_path_to_graph(path, out);
  }
  return out;
}

inline RawGraph circleGraph(BLCircle circ) {
  RawGraph out;
  {
    BLPath path;
    path.add_circle(circ);
    testutil::PathGraphUtils::add_path_to_graph(path, out);
  }
  return out;
}

TEST_CASE("[simple_boolean_ops][two_shapes] Boolean Ops on two shapes") {
  BooleanOptions op{};

  WHEN("Union on two rects") {
    auto g0 = rectGraph(BLRect(10, 10, 50, 50));
    auto g1 = rectGraph(BLRect(30, 30, 50, 50));

    auto res = PathGraph(boolean_op(g0, g1, op));

    {
      testutil::ImageContext ctx("simple_union_two_rects_0", 100, 100, 2.0);
      ctx.draw_raw_graph(res.rawGraph(), true);
    }
    {
      testutil::ImageContext ctx("simple_union_two_rects_1", 100, 100, 2.0);
      ctx.stroke_path(testutil::PathGraphUtils::graph_to_path(res));
    }
  }

  WHEN("Union on two circles") {
    auto g0 = circleGraph(BLCircle(300, 300, 250));
    auto g1 = circleGraph(BLCircle(400, 400, 250));

    auto res = PathGraph(boolean_op(g0, g1, op));

    {
      testutil::ImageContext ctx("simple_union_two_circles_0", 1000, 1000, 2.0);
      ctx.draw_raw_graph(res.rawGraph(), true);
    }
    {
      testutil::ImageContext ctx("simple_union_two_circles_1", 1000, 1000, 2.0);
      ctx.stroke_path(testutil::PathGraphUtils::graph_to_path(res));
    }
  }
}
