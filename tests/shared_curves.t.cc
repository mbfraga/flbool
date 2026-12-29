// Copyright (C) 2026 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

/// Checks curves that are equal, or have a part in common. Only the first of
/// them is flattened, see `CurvePart`.

#include "fl_boolean_op_priv.h"
#include "fl_edge_store.h"
#include "fl_path_graph_storage.h"
#include "fl_stable_snap_round.h"
#include "test_path.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

using namespace flbool;
using namespace flbool::test;

namespace {

/// Of the default grid
constexpr double kPixel = 0.01;

struct Shapes {
  std::string name;
  TestPath a;
  TestPath b;
};

const TestPath::Cmd kCubic{'C', {100, -150}, {250, -120}, {300, 40}};

/// Shapes that have curves in common, in all ways that differ
std::vector<Shapes> sharedShapes() {
  const TestPath::Cmd quad{'Q', {180, -260}, {}, {300, 40}};
  // Turns back in x and y, so it is several chains
  const TestPath::Cmd loop{'C', {400, 200}, {-150, 220}, {250, -30}};

  std::vector<Shapes> result;
  for (const auto &[name, curve] :
       {std::pair("cubic", kCubic), std::pair("quad", quad),
        std::pair("loop", loop)}) {
    auto add = [&, name = std::string(name)](
                   const char *kind, const TestPath &a, const TestPath &b) {
      result.push_back({name + ", " + kind, a, b});
      result.push_back({name + ", " + kind + ", swapped", b, a});
      result.push_back({name + ", " + kind + ", reversed", a, reversed(b)});
    };
    const Pt below{150, 200};
    const Pt above{150, -300};
    const auto whole = slice(curve, 0, 1, below);
    add("equal", whole, whole);
    add("other side", whole, slice(curve, 0, 1, above));
    add("overlapping", slice(curve, 0, 0.7, below),
        slice(curve, 0.3, 1, below));
    add("overlapping, other side", slice(curve, 0, 0.7, below),
        slice(curve, 0.3, 1, above));
    add("contained", whole, slice(curve, 0.3, 0.7, below));
    add("contained, other side", whole, slice(curve, 0.3, 0.7, above));
    add("divided", whole, divided(whole, 0.37));
    add("both divided", divided(whole, 0.6), divided(whole, 0.37));

    // Next to the shared part is a curve instead of a line, which starts in the
    // same direction
    auto neighbor = [&](double bend) {
      auto path = openSlice(curve, 0, 0.5);
      const auto part = path.cmds.back();
      const Pt mid = part.p;
      const Pt before = curve.type == 'C' ? part.c1 : part.c0;
      path.quad_to(2 * mid.x - before.x, 2 * mid.y - before.y, 330, bend);
      path.line_to(below.x, below.y);
      path.close();
      return path;
    };
    add("other neighbor", whole, neighbor(80));
    add("both with other neighbors", neighbor(-20), neighbor(80));
  }

  const auto round = circle(0, 0, 100);
  result.push_back({"circles", round, round});
  result.push_back({"circles, reversed", round, reversed(round)});
  result.push_back({"circles, divided", divided(round, 0.37), round});

  // A single curve that ends where it starts
  TestPath drop;
  drop.move_to(50, 20);
  drop.cubic_to(150, 120, -50, 120, 50, 20);
  drop.close();
  result.push_back({"drop", drop, drop});
  result.push_back({"drop, reversed", drop, reversed(drop)});

  // More than once in the same path
  auto twice = round;
  divided(reversed(round), 0.37).stream_to(twice);
  result.push_back({"twice", twice, round});
  result.push_back({"twice, swapped", round, twice});
  return result;
}

EdgeStore storeOf(const TestPath &a, const TestPath &b) {
  return create_edge_store(RawGraph::build_from_source(a),
                           RawGraph::build_from_source(b), BooleanOptions{});
}

/// Number of curve parts that are not flattened
size_t twinCount(const EdgeStore &store) {
  std::set<const CurvePart *> twins;
  for (int i = 0; i < int(store.chain_count()); ++i) {
    store.visit_twins(i, [&](const CurvePart &, const CurvePart &twin) {
      twins.insert(&twin);
    });
  }
  return twins.size();
}

}  // namespace

TEST_CASE("[shared_curves] every path has edges along all of its curves") {
  for (const auto &[name, a, b] : sharedShapes()) {
    CAPTURE(name);
    auto store = storeOf(a, b);
    CHECK(twinCount(store) > 0);
    StableSnapRound::run_partial(store, {});

    // Where the edges of each curve start and end
    std::map<std::pair<int, int>, std::vector<std::pair<double, double>>>
        ranges;
    double worst = 0;
    for (const auto &event :
         StableSnapRound::create_sweep_event_queue(store, 1 / kPixel)) {
      if (!event.m_left) {
        continue;
      }
      const auto &cookie = event.m_cookie;
      const auto [t0, t1] = cookie.m_time_range;
      CHECK(t0 < t1);
      ranges[{cookie.m_path_id, cookie.m_curve_index}].push_back({t0, t1});

      // The edge is where the cookie says, and has the same direction
      const auto *original = store.curve_at(cookie);
      REQUIRE(original);
      const auto curve = original->m_curve.to_cubic();
      const auto edge = event.m_original_is_reverse ? event.m_segment.reversed()
                                                    : event.m_segment;
      worst = std::max(
          {worst, length_squared_between_points(curve.value_at(t0), edge.p0()),
           length_squared_between_points(curve.value_at(t1), edge.pn())});
    }
    // Rounding, and a bit for flattening and crossings
    CHECK(std::sqrt(worst) < 3 * kPixel);

    size_t curveCount = 0;
    for (const auto *path : {&a, &b}) {
      curveCount += RawGraph::build_from_source(*path).mEdges.size();
    }
    CHECK(ranges.size() == curveCount);
    for (auto &[curve, times] : ranges) {
      CAPTURE(curve.first);
      CAPTURE(curve.second);
      std::ranges::sort(times);
      double t = 0;
      bool isConnected = true;
      for (const auto &[t0, t1] : times) {
        isConnected &= t0 == t;
        t = t1;
      }
      CHECK(isConnected);
      CHECK(t == 1);
    }
  }
}

TEST_CASE("[shared_curves] results are right") {
  for (const auto &[name, a, b] : sharedShapes()) {
    CAPTURE(name);
    CHECK(worstError(a, b, {}, 0.05) == 0);
    BooleanOptions opts;
    opts.m_winding_opA = opts.m_winding_opB = WindingOperator::EvenOdd;
    CHECK(worstError(a, b, opts, 0.05) == 0);
    for (const auto op : kOperators) {
      CHECK(allClosed(run(a, b, op)));
    }
  }
}

TEST_CASE("[shared_curves] equal shapes stay whole, or cancel out") {
  const auto shape = circle(0, 0, 300);
  for (const auto &other :
       {shape, reversed(shape), divided(shape, 0.37), divided(shape, 0.9)}) {
    for (const auto op :
         {BooleanOperator::Union, BooleanOperator::Intersection}) {
      // Curves of the first path are used where both have one
      CHECK(run(shape, other, op).cmds.size() == shape.cmds.size());
    }
    for (const auto op :
         {BooleanOperator::Exclusion, BooleanOperator::AWithoutB,
          BooleanOperator::BWithoutA}) {
      CHECK(run(shape, other, op).cmds.empty());
    }
  }
}

TEST_CASE("[shared_curves] equal curves are not flattened") {
  const auto shape = circle(0, 0, 300);
  for (const auto &other : {shape, reversed(shape)}) {
    auto store = storeOf(shape, other);
    REQUIRE(store.chain_count() == 4);
    for (int i = 0; i < 4; ++i) {
      CHECK(store.paths_of(i) == 3);
    }
    StableSnapRound::run_partial(store, {});
    CHECK(StableSnapRound::create_sweep_event_queue(store, 1 / kPixel).size() <
          100);
  }

  // Only the part in the middle, but not lines
  const auto store = storeOf(slice(kCubic, 0, 0.7, {150, 200}),
                             slice(kCubic, 0.3, 1, {150, 200}));
  CHECK(twinCount(store) > 0);
  for (int i = 0; i < int(store.chain_count()); ++i) {
    const auto &chain = store.pieces()[size_t(i)];
    CHECK((store.paths_of(i) != 3 || !store.is_line(chain)));
  }
  CHECK(twinCount(storeOf(rect(0, 0, 9, 9), rect(0, 0, 9, 9))) == 0);
}

TEST_CASE("[shared_curves] curves are the same up to half a pixel") {
  // All ends are close to the center of a pixel
  const auto shape = circle(0, 0, 100);
  for (const bool isEnd : {false, true}) {
    for (const double distance : {0.4, 0.6}) {
      CAPTURE(isEnd);
      CAPTURE(distance);
      auto other = shape;
      auto &cmd = other.cmds[1];
      (isEnd ? cmd.p : cmd.c0).y += distance * kPixel;
      // The end belongs to two curves
      const size_t moved = isEnd ? 2 : 1;
      CHECK(twinCount(storeOf(shape, other)) ==
            (distance < 0.5 ? 4 : 4 - moved));
      CHECK(worstError(shape, other, {}, 0.05) == 0);
    }
  }

  // Close enough, but an end is in another pixel
  auto a = shape;
  auto b = shape;
  a.cmds[1].p.y += 0.4 * kPixel;
  b.cmds[1].p.y += 0.6 * kPixel;
  CHECK(twinCount(storeOf(a, b)) == 2);
  CHECK(allClosed(run(a, b, BooleanOperator::Union)));
  CHECK(worstError(a, b, {}, 0.05) == 0);
}

TEST_CASE("[shared_curves][random] parts of the same curve") {
  for (unsigned seed = 1; seed <= 150; ++seed) {
    CAPTURE(seed);
    Random random(seed);
    const auto p = [&] { return random.point(); };
    const TestPath::Cmd curve{seed % 3 == 0 ? 'Q' : 'C', p(), p(), p()};
    const double a0 = random.between(0, 0.6);
    const double a1 = random.between(a0 + 0.1, 1);
    const double b0 = seed % 5 == 0 ? a0 : random.between(0, 0.6);
    const double b1 = seed % 4 == 0 ? a1 : random.between(b0 + 0.1, 1);
    const auto a = slice(curve, a0, a1, p());
    auto b = slice(curve, b0, b1, p());
    if (seed % 2 == 0) {
      b = reversed(b);
    }
    CHECK(worstError(a, b, {}, 0.05) == 0);
  }
}
