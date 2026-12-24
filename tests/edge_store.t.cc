// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the MIT license.
//
// Author: Martin B. Fraga

#include "fl_edge_store.h"
#include "fl_path_graph.h"
#include "testutil_image_context.h"
#include "testutil_path_graph_utils.h"

#include <blend2d/blend2d.h>
#include <doctest/doctest.h>
#include <fmt/format.h>

using namespace flbool;

TEST_CASE("[edge_store][test_colors] Test Colors") {
  WHEN("Adding a several circles") {
    testutil::ImageContext ctx("test_colors", 100, 100);
    for (auto i = 0; i < 7; ++i) {
      auto pos = static_cast<double>(i + 4) * 7.0;
      ctx.stroke_circle(BLCircle(pos, pos, 25));
    }
  }
}

TEST_CASE(
    "[edge_store][simple_graph] Produce simple edge store from simple graphs") {

  WHEN("Adding a simple rect") {
    RawGraph res;
    BLPath p;
    p.add_rect(BLRect(30, 30, 60, 30));
    testutil::PathGraphUtils::add_path_to_graph(p, res);
    auto o = testutil::PathGraphUtils::graph_to_path(PathGraph(std::move(res)));

    testutil::ImageContext ctx("edge_store_simple_rect", 100, 100);
    ctx.stroke_path(o);
  }

  WHEN("Adding a simple circle") {
    RawGraph res;
    BLPath p;
    p.add_circle(BLCircle(50, 50, 30));
    testutil::PathGraphUtils::add_path_to_graph(p, res);
    auto o = testutil::PathGraphUtils::graph_to_path(PathGraph(std::move(res)));

    testutil::ImageContext ctx("edge_store_simple_circle", 100, 100);
    ctx.stroke_path(o);
  }

  WHEN("Adding a two circles") {
    RawGraph res;
    {
      BLPath p;
      p.add_circle(BLCircle(50, 50, 30));
      testutil::PathGraphUtils::add_path_to_graph(p, res);
    }
    {
      BLPath p;
      p.add_circle(BLCircle(60, 60, 30));
      testutil::PathGraphUtils::add_path_to_graph(p, res);
    }
    auto o = testutil::PathGraphUtils::graph_to_path(PathGraph(std::move(res)));

    testutil::ImageContext ctx("edge_store_simple_two_circles", 100, 100);
    ctx.stroke_path(o);
  }
}
