// Copyright (C) 2026 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

/// Checks `clip_lines`

#include "test_path.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <string>
#include <vector>

using namespace flbool;
using namespace flbool::test;

namespace {

TestPath clip(const TestPath &lines,
              const TestPath &area,
              ClipSide side,
              const BooleanOptions &opts = {}) {
  TestPath result;
  REQUIRE(clip_lines(lines, area, side, opts, &result) == BooleanStatus::Ok);
  return result;
}

TestPath inside(const TestPath &lines, const TestPath &area) {
  return clip(lines, area, ClipSide::Inside);
}

TestPath outside(const TestPath &lines, const TestPath &area) {
  return clip(lines, area, ClipSide::Outside);
}

TestPath openLine(const std::vector<Pt> &pts) {
  auto path = polygon(pts);
  path.cmds.pop_back();
  return path;
}

/// Like SVG path data, with points rounded to integers
std::string str(const TestPath &path) {
  std::string out;
  for (const auto &cmd : path.cmds) {
    out += cmd.type;
    if (cmd.type != 'Z') {
      out += std::to_string(std::lround(cmd.p.x)) + "," +
             std::to_string(std::lround(cmd.p.y)) + " ";
    }
  }
  return out;
}

/// Lines of the path as it is drawn, without closing open figures
Lines drawnLines(const TestPath &path) {
  return flatten(path, 256, false);
}

double length(const TestPath &path) {
  return test::length(drawnLines(path));
}

}  // namespace

TEST_CASE("[clip_lines] line through a square, and through its hole") {
  auto area = rect(10, 10, 80, 80);
  const auto line = openLine({{0, 50}, {100, 50}});
  CHECK(str(inside(line, area)) == "M10,50 L90,50 ");
  CHECK(str(outside(line, area)) == "M0,50 L10,50 M90,50 L100,50 ");

  polygon({{40, 40}, {40, 60}, {60, 60}, {60, 40}}).stream_to(area);
  CHECK(str(inside(line, area)) == "M10,50 L40,50 M60,50 L90,50 ");
  CHECK(str(outside(line, area)) ==
        "M0,50 L10,50 M40,50 L60,50 M90,50 L100,50 ");
}

TEST_CASE("[clip_lines] the direction is kept") {
  const auto area = rect(10, 10, 80, 80);
  CHECK(str(inside(openLine({{100, 50}, {50, 50}, {50, 100}}), area)) ==
        "M90,50 L50,50 L50,90 ");
}

TEST_CASE("[clip_lines] lines that only touch the outline are not split") {
  const auto area = rect(10, 10, 80, 80);
  // Through a corner, with nothing else in the area
  const auto corner = openLine({{0, 20}, {20, 0}});
  CHECK(str(outside(corner, area)) == "M0,20 L20,0 ");
  CHECK(inside(corner, area).cmds.empty());
  // A corner of the line touches an edge
  const auto touching = openLine({{0, 0}, {10, 50}, {0, 100}});
  CHECK(str(outside(touching, area)) == "M0,0 L10,50 L0,100 ");
  CHECK(inside(touching, area).cmds.empty());
  // From the inside
  const auto within = openLine({{50, 20}, {10, 50}, {50, 80}});
  CHECK(str(inside(within, area)) == "M50,20 L10,50 L50,80 ");
  CHECK(outside(within, area).cmds.empty());
}

TEST_CASE("[clip_lines] lines on the outline are inside") {
  // In both directions, on every side, and drawn twice
  const auto area = rect(10, 10, 80, 80);
  for (const auto &line :
       {openLine({{0, 10}, {100, 10}}), openLine({{100, 90}, {0, 90}}),
        openLine({{10, 0}, {10, 100}}), openLine({{90, 100}, {90, 0}})}) {
    CAPTURE(str(line));
    CHECK(length(inside(line, area)) == doctest::Approx(80));
    CHECK(length(outside(line, area)) == doctest::Approx(20));

    auto twice = line;
    line.stream_to(twice);
    CHECK(length(inside(twice, area)) == doctest::Approx(160));
  }
  CHECK(str(inside(area, area)) ==
        str(area).insert(str(area).size() - 1, "L10,10 "));
  CHECK(outside(area, area).cmds.empty());

  // Not an outline, as both sides are filled the same way
  auto halves = rect(0, 0, 50, 100);
  rect(50, 0, 50, 100).stream_to(halves);
  CHECK(str(inside(openLine({{50, 0}, {50, 100}}), halves)) ==
        "M50,0 L50,100 ");
}

TEST_CASE("[clip_lines] curves on the outline are inside") {
  const TestPath::Cmd cubic{'C', {100, -150}, {250, -120}, {300, 40}};
  const TestPath::Cmd quad{'Q', {180, -260}, {}, {300, 40}};
  for (const auto &curve : {cubic, quad}) {
    CAPTURE(curve.type);
    auto linesOf = [&](double t0, double t1) {
      return openSlice(curve, t0, t1);
    };
    auto areaOf = [&](double t0, double t1, double y) {
      return slice(curve, t0, t1, {150, y});
    };

    for (const double y : {200.0, -400.0}) {  // On either side
      CAPTURE(y);
      // Whole, also if both or only one of them is divided
      const auto line = linesOf(0, 1);
      for (const auto &area : {areaOf(0, 1, y), reversed(areaOf(0, 1, y)),
                               divided(areaOf(0, 1, y), 0.37)}) {
        for (const auto &lines :
             {line, linesOf(1, 0), divided(line, 0.37), divided(line, 0.6)}) {
          const auto in = inside(lines, area);
          CHECK(str(in) == str(lines));
          CHECK(outside(lines, area).cmds.empty());
        }
      }

      // The rest is not on the outline, and outside of the area
      const auto area = areaOf(0.3, 0.7, y);
      const auto in = inside(line, area);
      const auto out = outside(line, area);
      CHECK(in.cmds.size() == 2);
      CHECK(out.cmds.size() == 4);
      CHECK(length(in) ==
            doctest::Approx(length(linesOf(0.3, 0.7))).epsilon(1e-4));
      CHECK(length(out) ==
            doctest::Approx(length(linesOf(0, 0.3)) + length(linesOf(0.7, 1)))
                .epsilon(1e-4));
      // Goes on inside of the area where it leaves the outline, or not at all
      CHECK(str(inside(linesOf(0.4, 0.6), area)) == str(linesOf(0.4, 0.6)));
    }
  }
}

TEST_CASE("[clip_lines] curves on the outline that are drawn again") {
  // Every copy is inside, however it is drawn and where the area is
  const auto area = circle(0, 0, 100);
  auto lines = area;
  double expected = length(area);
  for (const auto &copy : {area, reversed(area), divided(area, 0.37),
                           reversed(divided(area, 0.8))}) {
    copy.stream_to(lines);
    expected += length(area);
    CHECK(length(inside(lines, area)) == doctest::Approx(expected));
    CHECK(outside(lines, area).cmds.empty());

    // With the area around it
    auto hole = rect(-200, -200, 400, 400);
    reversed(area).stream_to(hole);
    CHECK(length(inside(lines, hole)) == doctest::Approx(expected));
    CHECK(outside(lines, hole).cmds.empty());
  }

  // Each copy stays where it was drawn
  CHECK(str(inside(lines, area)) == str(lines));
}

TEST_CASE("[clip_lines] a line that crosses itself or others stays whole") {
  const auto area = rect(0, 0, 200, 200);
  const auto cross =
      openLine({{10, 10}, {190, 190}, {190, 10}, {10, 190}, {100, 5}});
  CHECK(str(inside(cross, area)) == str(cross));

  TestPath loop;
  loop.move_to(20, 150);
  loop.cubic_to(280, 0, -80, 0, 180, 150);
  loop.move_to(20, 60);
  loop.quad_to(100, 100, 180, 60);
  CHECK(str(inside(loop, area)) == str(loop));
}

TEST_CASE("[clip_lines] closed figures are closed outlines") {
  const auto square = rect(20, 20, 60, 60);
  // Whole ones stay closed, with an explicit last line as in other results
  CHECK(str(inside(square, rect(0, 0, 100, 100))) ==
        "M20,20 L80,20 L80,80 L20,80 L20,20 Z");
  // The closing line is cut, and what is left goes on over the start
  CHECK(str(inside(square, rect(0, 0, 50, 50))) == "M20,50 L20,20 L50,20 ");
  // Its closing line does not exist if it is open
  auto open = square;
  open.cmds.pop_back();
  CHECK(str(inside(open, rect(0, 0, 50, 50))) == "M20,20 L50,20 ");
  // Ending at the start is not the same as closing it
  open.line_to(20, 20);
  CHECK(str(inside(open, rect(0, 0, 100, 100))) == str(open));
  open.close();
  CHECK(str(inside(open, rect(0, 0, 100, 100))) == str(open));

  // A single curve, cut far from its start
  TestPath drop;
  drop.move_to(50, 20);
  drop.cubic_to(150, 120, -50, 120, 50, 20);
  drop.close();
  const auto top = inside(drop, rect(0, 0, 100, 60));
  CHECK(std::ranges::count(top.cmds, 'M', &TestPath::Cmd::type) == 1);
  CHECK(std::ranges::count(top.cmds, 'C', &TestPath::Cmd::type) == 2);
  CHECK(str(inside(drop, rect(0, 0, 100, 100))) == "M50,20 C50,20 Z");
}

TEST_CASE("[clip_lines] winding operator and open figures of the area") {
  auto area = rect(0, 0, 100, 100);
  rect(25, 25, 50, 50).stream_to(area);
  area.cmds.pop_back();
  const auto line = openLine({{-10, 50}, {50, 50}});
  BooleanOptions opts;
  CHECK(str(clip(line, area, ClipSide::Inside, opts)) == "M0,50 L50,50 ");
  opts.m_winding_opA = WindingOperator::EvenOdd;
  CHECK(str(clip(line, area, ClipSide::Inside, opts)) == "M0,50 L25,50 ");
}

TEST_CASE("[clip_lines] empty and invalid input") {
  const TestPath empty;
  const auto area = rect(0, 0, 10, 10);
  const auto line = openLine({{2, 2}, {8, 8}});
  CHECK(inside(empty, area).cmds.empty());
  CHECK(inside(empty, empty).cmds.empty());
  CHECK(inside(line, empty).cmds.empty());
  CHECK(str(outside(line, empty)) == str(line));

  TestPath result;
  CHECK(clip_lines(line, area, ClipSide::Inside, {}, nullptr) ==
        BooleanStatus::NoResult);
  BooleanOptions opts;
  opts.m_snap_round_tolerance = 0;
  CHECK(clip_lines(line, area, ClipSide::Inside, opts, &result) ==
        BooleanStatus::InvalidTolerance);
  const auto bad = openLine({{0, 0}, {std::nan(""), 0}});
  CHECK(clip_lines(bad, area, ClipSide::Inside, {}, &result) ==
        BooleanStatus::InvalidCoordinate);
  CHECK(clip_lines(line, bad, ClipSide::Inside, {}, &result) ==
        BooleanStatus::InvalidCoordinate);
  CHECK(result.cmds.empty());
}

TEST_CASE("[clip_lines][random] every part is on the right side, once") {
  for (unsigned seed = 1; seed <= 60; ++seed) {
    CAPTURE(seed);
    Random random(seed);
    // On a grid, so that many lines are on the outline or meet its corners
    const double grid = seed % 2 == 0 ? 20 : 0;
    auto lines = random.polygon(6, grid);
    random.curves(4, seed % 4 < 2).stream_to(lines);
    if (seed % 3 == 0) {
      lines.cmds.pop_back();
    }
    auto area = random.polygon(7, grid);
    random.circle().stream_to(area);

    for (const auto winding :
         {WindingOperator::NonZero, WindingOperator::EvenOdd}) {
      CAPTURE(int(winding));
      BooleanOptions opts;
      opts.m_winding_opA = winding;
      const auto in = clip(lines, area, ClipSide::Inside, opts);
      const auto out = clip(lines, area, ClipSide::Outside, opts);
      CHECK(length(in) + length(out) ==
            doctest::Approx(length(lines)).epsilon(0.001));

      const auto outline = flatten(area);
      const auto original = drawnLines(lines);
      int bad = 0;
      for (const auto *part : {&in, &out}) {
        const auto partLines = drawnLines(*part);
        // Not every line, as curves have many
        for (size_t i = 0; i < partLines.size(); i += 7) {
          const auto &[a, b] = partLines[i];
          const Pt mid{(a.x + b.x) / 2, (a.y + b.y) / 2};
          bad += !isNear(original, mid, 0.05);
          bad += !isNear(outline, mid, 0.05) &&
                 isInside(outline, mid, winding) != (part == &in);
        }
      }
      CHECK(bad == 0);
    }
  }
}
