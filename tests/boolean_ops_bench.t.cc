// Copyright (C) 2026 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#include <blend2d/blend2d.h>
#include <doctest/doctest.h>
#include <nanobench.h>

#include "fl_boolean_op_priv.h"
#include "fl_path_graph_storage.h"

#include "testutil_image_context.h"
#include "testutil_path_graph_utils.h"

#include <cassert>
#include <format>

using namespace flbool;

static constexpr int kWC = 1;

namespace {

RawGraph run_union(const std::vector<RawGraph> &targets, double pixel_size) {
  auto res = targets.front();
  for (auto i = 1; i < targets.size(); ++i) {
    res = boolean_op(res, targets[i],
                     BooleanOptions{}.with_pixel_tolerance(pixel_size));
  }
  return res;
}

void run_perf(const std::string &msg, const std::vector<RawGraph> targets,
              double pixel_size) {
  RawGraph out;
  FL_ASSERT(targets.size() >= 2);
  int ct;
  ankerl::nanobench::Bench().warmup(kWC).minEpochIterations(10).run(
      std::format("Boolean  {}: pixel_size {}", msg, pixel_size),
      [&]() { out = run_union(targets, pixel_size); });
  ankerl::nanobench::doNotOptimizeAway(ct);
}

} // namespace

TEST_CASE("[bench][booleanops][circles] benchmark BooleanOps on two exact"
          "circles" *
          doctest::skip()) {
  auto a = testutil::PathGraphUtils::graph_from_circle(BLCircle(500, 500, 300));
  auto b = testutil::PathGraphUtils::graph_from_circle(BLCircle(500, 500, 300));

  std::string msg = "TWO Exactly overlapping circles";

  run_perf(msg, {a, b}, 1);
  run_perf(msg, {a, b}, 2);
}

TEST_CASE("[bench][booleanops][circles] benchmark BooleanOps on two almost equal "
          "circles" *
          doctest::skip()) {
  // Many short pieces for the stitching to deal with
  auto a = testutil::PathGraphUtils::graph_from_circle(BLCircle(500, 500, 300));
  auto b =
      testutil::PathGraphUtils::graph_from_circle(BLCircle(500.01, 500, 300));

  run_perf("TWO almost equal circles", {a, b}, 1);
}

TEST_CASE("[bench][booleanops][circles] benchmark BooleanOps on two overlapping"
          "circles" *
          doctest::skip()) {

  auto a = testutil::PathGraphUtils::graph_from_circle(BLCircle(500, 500, 300));
  auto b = testutil::PathGraphUtils::graph_from_circle(BLCircle(800, 800, 300));

  std::string msg = "TWO partially overlapping circles";

  run_perf(msg, {a, b}, 1);
  run_perf(msg, {a, b}, 2);
}

TEST_CASE(
    "[bench][booleanops][circles] benchmark BooleanOps on three overlapping"
    "circles" *
    doctest::skip()) {

  auto a = testutil::PathGraphUtils::graph_from_circle(BLCircle(500, 500, 300));
  auto b = testutil::PathGraphUtils::graph_from_circle(BLCircle(800, 800, 300));
  auto c = testutil::PathGraphUtils::graph_from_circle(BLCircle(600, 600, 300));

  std::string msg = "THREE partially overlapping circles";

  run_perf(msg, {a, b, c}, 1);
  run_perf(msg, {a, b, c}, 2);
}

TEST_CASE(
    "[bench][booleanops][circles] benchmark BooleanOps on three overlapping"
    "circles" *
    doctest::skip()) {
  // I on purpose don't scale thesholds to preserve details at the pixel level.
  // For applications with arbitrary scales it is a bit more questionable what's
  // better
  for (auto mult : std::vector<int>{1, 10, 100, 1000, 10000}) {
    std::vector<RawGraph> graphs;

    for (auto i = 0; i < 3; ++i) {
      auto pos = 2 * mult + i * mult;
      graphs.push_back(testutil::PathGraphUtils::graph_from_circle(
          BLCircle(pos, pos, mult)));
    }

    std::string msg = std::format("THREE with SIZE MULT:{}", mult);

    run_perf(msg, graphs, 1);
    run_perf(msg, graphs, 2);

    testutil::ImageContext ctx(msg, 600, 600, 2.0);
    ctx.draw_raw_graph(run_union(graphs, 1), true, 60.0 / double(mult));
  }
}
