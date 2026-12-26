// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

/// Checks the outline of simple results segment by segment. Whether results are
/// the right region in general is up to `boolean_op_winding.t.cc`.

#include "test_path.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <string>
#include <vector>

using namespace flbool;
using namespace flbool::test;

namespace {

/// The same outline in the other direction. Only for a single closed figure.
TestPath reversed(const TestPath &path) {
  const auto &cmds = path.cmds;
  const size_t last = cmds.size() - 2;  // Before the Z
  TestPath out;
  out.move_to(cmds[last].p.x, cmds[last].p.y);
  for (size_t i = last; i > 0; --i) {
    const auto &c = cmds[i];
    const auto to = cmds[i - 1].p;
    if (c.type == 'C') {
      out.cubic_to(c.c1.x, c.c1.y, c.c0.x, c.c0.y, to.x, to.y);
    } else {
      out.line_to(to.x, to.y);
    }
  }
  out.close();
  return out;
}

TestPath unite(const TestPath &a, const TestPath &b) {
  TestPath result;
  REQUIRE(boolean_op({&a, &b}, BooleanOptions{}.with_pixel_tolerance(1.0),
                     &result) == BooleanStatus::Ok);
  return result;
}

std::string commands(const TestPath &path) {
  std::string out;
  for (const auto &cmd : path.cmds) {
    out += cmd.type;
  }
  return out;
}

/// Whether the vertices of `path` are `expected`, in any order
void checkVertices(const TestPath &path, const std::vector<Pt> &expected) {
  std::vector<Pt> vertices;
  for (const auto &cmd : path.cmds) {
    // Figures end where they start, so M is a repeated vertex. The last line
    // may be left to Z, but then M is the only one with that point.
    if (cmd.type != 'Z' && std::ranges::none_of(vertices, [&cmd](Pt p) {
          return isNear({p, p}, cmd.p, 1e-6);
        })) {
      vertices.push_back(cmd.p);
    }
  }
  CHECK(vertices.size() == expected.size());
  for (const auto &p : expected) {
    CAPTURE(p.x);
    CAPTURE(p.y);
    CHECK(std::ranges::any_of(vertices,
                              [&p](Pt v) { return isNear({v, v}, p, 1e-6); }));
  }
}

}  // namespace

TEST_CASE("[simple_boolean_ops] union of rects that do not overlap") {
  const auto result = unite(rect(10, 10, 10, 10), rect(60, 60, 10, 10));
  CHECK(std::ranges::count(result.cmds, 'M', &TestPath::Cmd::type) == 2);
  CHECK(allClosed(result));
  checkVertices(result, {{10, 10},
                         {20, 10},
                         {20, 20},
                         {10, 20},
                         {60, 60},
                         {70, 60},
                         {70, 70},
                         {60, 70}});
}

TEST_CASE("[simple_boolean_ops] union of rects that overlap") {
  const auto a = rect(10, 10, 50, 50);
  const auto b = rect(30, 30, 50, 50);
  for (const bool reverse : {false, true}) {
    CAPTURE(reverse);
    const auto result = reverse ? unite(reversed(a), reversed(b)) : unite(a, b);
    CHECK(std::ranges::count(result.cmds, 'M', &TestPath::Cmd::type) == 1);
    CHECK(allClosed(result));
    checkVertices(result, {{10, 10},
                           {60, 10},
                           {60, 30},
                           {80, 30},
                           {80, 80},
                           {30, 80},
                           {30, 60},
                           {10, 60}});
  }
}

TEST_CASE("[simple_boolean_ops] union of circles that overlap") {
  const auto a = circle(300, 300, 250);
  const auto b = circle(400, 400, 250);
  for (const bool reverse : {false, true}) {
    CAPTURE(reverse);
    const auto result = reverse ? unite(reversed(a), reversed(b)) : unite(a, b);
    // Two whole curves of each, and one that is cut
    CHECK(commands(result) == "MCCCCCCZ");
    CHECK(allClosed(result));
  }
}

TEST_CASE("[simple] paths that go back over themselves leave nothing there") {
  // All up to (20, 100) and back are on one line, which has no area. So only
  // the triangle to (100, 100) is left.
  const auto line = polygon({{60, 80}, {40, 90}, {100, 60}, {100, 100}});

  TestPath quad;
  quad.move_to(60, 80);
  quad.quad_to(20, 100, 100, 60);
  quad.line_to(100, 100);
  quad.close();

  TestPath cubic;
  cubic.move_to(60, 80);
  cubic.cubic_to(20, 100, 40, 90, 100, 60);
  cubic.line_to(100, 100);
  cubic.close();

  const auto other = rect(200, 200, 10, 10);
  for (const auto &path : {line, quad, cubic}) {
    TestPath result;
    REQUIRE(boolean_op({&path, &other},
                       {.m_operator = BooleanOperator::AWithoutB},
                       &result) == BooleanStatus::Ok);
    CHECK(commands(result) == "MLLLZ");
    for (const auto &cmd : result.cmds) {
      CHECK((cmd.type == 'Z' || cmd.p.x > 59.9));
    }
  }
}

TEST_CASE("[simple] an edge is split where the next one goes back over it") {
  // The third point is on the first edge, except for rounding errors. The tip
  // that both edges share has no area, so it should not be in the result.
  const Pt tip{47.941176470588, 20.588235294118};
  const auto a =
      polygon({{70, 50}, tip, {58.75, 35}, {95.61, 7.35}, {106.86, 22.35}});
  const auto b = rect(50, 40, 20, 50);
  for (const auto op : kOperators) {
    CAPTURE(int(op));
    TestPath result;
    REQUIRE(boolean_op({&a, &b}, {.m_operator = op}, &result) ==
            BooleanStatus::Ok);
    CHECK(!result.cmds.empty());
    for (const auto &cmd : result.cmds) {
      CHECK((cmd.type == 'Z' || std::abs(cmd.p.x - tip.x) > 1 ||
             std::abs(cmd.p.y - tip.y) > 1));
    }
  }
}
