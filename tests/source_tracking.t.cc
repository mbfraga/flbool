// Copyright (C) 2026 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

/// Checks that `IPathSink::source` leads from every segment of a result to the
/// curve that it comes from

#include "test_path.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

using namespace flbool;
using namespace flbool::test;

namespace {

/// How far a segment may be from its source: 4 pixels of the default grid for
/// stitching, 4 for gaps, and some for rounding and flattening
constexpr double kMaxDrift = 0.1;

/// Also records the source of every command
struct SourcedPath : TestPath {
  void source(const SegmentSource &source) override {
    // One for each command that draws, and none left over from the one before
    CHECK(sources.size() <= cmds.size());
    sources.resize(cmds.size());
    sources.push_back(source);
  }

  std::vector<SegmentSource> sources;
};

double distance(Pt a, Pt b) {
  return std::hypot(a.x - b.x, a.y - b.y);
}

/// Point of the curve that the command at `index` draws, or the closing line
Pt pointAt(const TestPath &path, size_t index, double t) {
  Pt start, cur;
  for (size_t i = 0; i < index; ++i) {
    const auto &cmd = path.cmds[i];
    cur = cmd.type == 'Z' ? start : cmd.p;
    if (cmd.type == 'M') {
      start = cur;
    }
  }

  auto cmd = path.cmds[index];
  if (cmd.type == 'Z') {
    cmd = {'L', {}, {}, start};
  }
  return pointOn(cur, cmd, t);
}

SourcedPath run(const std::vector<const IPathSource *> &paths,
                BooleanOperator op,
                bool stitch = true) {
  BooleanOptions opts;
  opts.m_operator = op;
  opts.m_stitch = stitch;
  SourcedPath result;
  REQUIRE(boolean_op(paths, opts, &result) == BooleanStatus::Ok);
  return result;
}

/// Checks that every segment of `result` is the part of the curve that its
/// source says
void checkSources(const std::vector<const TestPath *> &paths,
                  const SourcedPath &result) {
  double worst = 0;
  for (size_t i = 0; i < result.cmds.size(); ++i) {
    const char type = result.cmds[i].type;
    if (type == 'M' || type == 'Z') {
      continue;
    }
    REQUIRE(i < result.sources.size());
    const auto &source = result.sources[i];
    REQUIRE(source.m_path >= 0);
    REQUIRE(size_t(source.m_path) < paths.size());
    const auto &path = *paths[size_t(source.m_path)];
    REQUIRE(source.m_command >= 0);
    REQUIRE(size_t(source.m_command) < path.cmds.size());

    const auto command = size_t(source.m_command);
    CHECK((path.cmds[command].type == 'Z' ? 'L' : path.cmds[command].type) ==
          type);
    for (const double t : {0.0, 0.5, 1.0}) {
      worst = std::max(worst,
                       distance(pointAt(path, command,
                                        std::lerp(source.m_t0, source.m_t1, t)),
                                pointAt(result, i, t)));
    }
  }
  CHECK(worst <= kMaxDrift);
}

}  // namespace

TEST_CASE("[source_tracking] commands are counted like the caller does") {
  // The first figure is left open, and the second one is closed by `close`
  TestPath path;
  path.move_to(0, 0);
  path.line_to(10, 0);
  path.line_to(10, 10);
  path.move_to(20, 0);
  path.line_to(30, 0);
  path.line_to(30, 10);
  path.close();

  const auto result = run({nullptr, &path}, BooleanOperator::Union);
  std::vector<int> commands;
  for (size_t i = 0; i < result.sources.size(); ++i) {
    if (result.cmds[i].type == 'L') {
      CHECK(result.sources[i].m_path == 1);
      commands.push_back(result.sources[i].m_command);
    }
  }
  std::ranges::sort(commands);
  CHECK(commands == std::vector{-1, 1, 2, 4, 5, 6});
}

TEST_CASE("[source_tracking] parts of lines, also if reversed") {
  const auto a = rect(0, 0, 100, 100);
  const auto b = rect(50, 25, 100, 50);
  const auto result = run({&a, &b}, BooleanOperator::AWithoutB);
  checkSources({&a, &b}, result);

  // The right side of `a` is cut in two, and the sides of `b` go backwards
  int fromA = 0;
  for (size_t i = 0; i < result.sources.size(); ++i) {
    const auto &[path, command, t0, t1] = result.sources[i];
    if (path == 0 && command == 2) {
      ++fromA;
      CHECK(t1 - t0 == doctest::Approx(0.25));
    } else if (path == 1) {
      CHECK(t1 < t0);
    }
  }
  CHECK(fromA == 2);
}

TEST_CASE("[source_tracking] curves that several paths share") {
  const auto whole = circle(100, 100, 80);
  const auto other = reversed(divided(whole, 0.37));
  auto withLid = divided(whole, 0.8);  // Half of it, with another neighbor
  withLid.cmds.resize(5);
  withLid.quad_to(100, -50, 180, 100);
  withLid.close();
  auto twice = other;
  whole.stream_to(twice);

  for (const auto op : kOperators) {
    CAPTURE(int(op));
    for (const bool stitch : {false, true}) {
      CAPTURE(stitch);
      const TestPath *paths[] = {&whole, &other, &withLid, &twice};
      for (const auto *a : paths) {
        checkSources({a}, run({a}, op, stitch));
        for (const auto *b : paths) {
          const auto result = run({a, b}, op, stitch);
          checkSources({a, b}, result);
          for (const auto *c : paths) {
            checkSources({a, b, c}, run({a, b, c}, op, stitch));
          }
        }
      }
    }
  }

  // The first path is the source where both have the curve
  const auto result = run({&whole, &other}, BooleanOperator::Union);
  for (size_t i = 1; i < result.cmds.size(); ++i) {
    if (result.cmds[i].type != 'Z') {
      CHECK(result.sources[i].m_path == 0);
      CHECK(result.sources[i].m_t0 == 0);
      CHECK(result.sources[i].m_t1 == 1);
    }
  }
}

TEST_CASE("[source_tracking][random] segments are close to their source") {
  for (unsigned seed = 1; seed <= 60; ++seed) {
    CAPTURE(seed);
    Random random(seed);
    const bool isCubic = seed % 2 == 0;
    const auto a = random.curves(4, isCubic);
    const auto b = random.polygon(5);
    const auto c = random.circle();
    for (const auto op : kOperators) {
      CAPTURE(int(op));
      for (const bool stitch : {false, true}) {
        CAPTURE(stitch);
        checkSources({&a, &b}, run({&a, &b}, op, stitch));
        checkSources({&a}, run({&a}, op, stitch));
        // The first steps cut curves that are cut again later
        checkSources({&a, &b, &c}, run({&a, &b, &c}, op, stitch));
      }
    }
  }
}

namespace {

/// Ellipse of the arcs of an SVG path
struct Ellipse {
  Pt center;
  Pt radii;
  double rotation;

  /// Point of the unit circle that `pt` corresponds to
  [[nodiscard]] Pt toUnit(Pt pt) const {
    const double x = pt.x - center.x;
    const double y = pt.y - center.y;
    const double c = std::cos(rotation);
    const double s = std::sin(rotation);
    return {(x * c + y * s) / radii.x, (y * c - x * s) / radii.y};
  }

  [[nodiscard]] Pt fromUnit(Pt pt) const {
    const double c = std::cos(rotation);
    const double s = std::sin(rotation);
    const double x = pt.x * radii.x;
    const double y = pt.y * radii.y;
    return {center.x + x * c - y * s, center.y + x * s + y * c};
  }
};

/// SVG arc: `A radii rotation isLarge isPositive to`
struct Arc {
  Pt from;
  Pt radii;
  double rotation;
  bool isLarge;
  bool isPositive;  ///< Direction, called "sweep" in SVG
  Pt to;

  /// Finds the center like an SVG renderer does
  [[nodiscard]] Ellipse ellipse() const {
    // Both ends on a unit circle, which is on one side of the middle
    Ellipse result{{0, 0}, radii, rotation};
    const Pt a = result.toUnit(from);
    const Pt b = result.toUnit(to);
    const Pt half{(b.x - a.x) / 2, (b.y - a.y) / 2};
    const double lengthSq = half.x * half.x + half.y * half.y;
    const double side = (isLarge == isPositive ? -1 : 1) *
                        std::sqrt(std::max(0.0, 1 / lengthSq - 1));
    result.center = result.fromUnit(
        {(a.x + b.x) / 2 - side * half.y, (a.y + b.y) / 2 + side * half.x});
    return result;
  }
};

}  // namespace

TEST_CASE("[source_tracking] arcs can be restored") {
  // Three quarters of an ellipse as three cubics, closed by a corner
  const Ellipse ellipse{{100, 100}, {80, 50}, 0.4};
  constexpr int kArcCubics = 3;
  auto path = circle(0, 0, 1);
  path.cmds.resize(1 + kArcCubics);
  for (auto &cmd : path.cmds) {
    for (Pt *p : {&cmd.c0, &cmd.c1, &cmd.p}) {
      *p = ellipse.fromUnit(*p);
    }
  }
  path.line_to(100, 100);
  path.close();
  auto isArc = [](const SegmentSource &source) {
    return source.m_path == 0 && source.m_command >= 1 &&
           source.m_command <= kArcCubics;
  };

  const auto band = rect(90, 0, 25, 200);
  for (const auto op : {BooleanOperator::Union, BooleanOperator::Intersection,
                        BooleanOperator::AWithoutB}) {
    CAPTURE(int(op));
    const auto result = run({&path, &band}, op);
    int arcs = 0;
    for (size_t first = 0; first < result.sources.size(); ++first) {
      if (!isArc(result.sources[first])) {
        continue;
      }
      // Join segments that continue the arc. A figure may start within one, so
      // that arc is cut in two, which is still right.
      size_t last = first;
      auto position = [&](size_t i, double t) {
        return result.sources[i].m_command - 1 + t;
      };
      while (
          last + 1 < result.sources.size() && isArc(result.sources[last + 1]) &&
          std::abs(position(last, result.sources[last].m_t1) -
                   position(last + 1, result.sources[last + 1].m_t0)) < 0.01) {
        ++last;
      }

      const double t0 = position(first, result.sources[first].m_t0);
      const double t1 = position(last, result.sources[last].m_t1);
      const Arc arc{
          pointAt(result, first, 0), ellipse.radii, ellipse.rotation,
          std::abs(t1 - t0) > 2,     t1 > t0,       pointAt(result, last, 1)};
      const auto restored = arc.ellipse();
      ++arcs;

      for (size_t i = first; i <= last; ++i) {
        for (const double t : {0.0, 0.25, 0.5, 0.75, 1.0}) {
          const auto unit = restored.toUnit(pointAt(result, i, t));
          // In units of about a radius
          CHECK(std::abs(std::hypot(unit.x, unit.y) - 1) < 0.002);
        }
      }
      first = last;
    }
    CHECK(arcs >= 2);
  }
}
