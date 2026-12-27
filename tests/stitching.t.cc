// Copyright (C) 2026 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

/// Checks how well pieces of the result are joined, see `plans/stitching.md`.
/// Whether the result is the right region is up to `boolean_op_winding.t.cc`.

#include "fl_vertex_index.h"
#include "test_path.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <string>
#include <vector>

using namespace flbool;
using namespace flbool::test;

namespace {

/// How far joining may move an outline: 4 pixels of the default snap rounding
/// grid, plus one for rounding
constexpr double kMaxDrift = 0.05;

template <typename Fn>
TestPath transformed(TestPath path, Fn fn) {
  for (auto &cmd : path.cmds) {
    for (Pt *p : {&cmd.c0, &cmd.c1, &cmd.p}) {
      *p = fn(*p);
    }
  }
  return path;
}

TestPath moved(const TestPath &path, double x, double y) {
  return transformed(path, [=](Pt p) { return Pt{p.x + x, p.y + y}; });
}

/// Around the origin
TestPath rotated(const TestPath &path, double degrees) {
  const double angle = degrees * std::numbers::pi / 180;
  const double sin = std::sin(angle);
  const double cos = std::cos(angle);
  return transformed(path, [=](Pt p) {
    return Pt{p.x * cos - p.y * sin, p.x * sin + p.y * cos};
  });
}

/// Splits every segment at `t`. This does not change the outline.
TestPath split(const TestPath &path, double t) {
  auto mix = [t](Pt a, Pt b) {
    return Pt{std::lerp(a.x, b.x, t), std::lerp(a.y, b.y, t)};
  };
  TestPath out;
  Pt start, cur;
  auto addLine = [&](Pt to) {
    const auto mid = mix(cur, to);
    out.line_to(mid.x, mid.y);
    out.line_to(to.x, to.y);
  };
  for (const auto &c : path.cmds) {
    switch (c.type) {
      case 'M':
        out.move_to(c.p.x, c.p.y);
        start = c.p;
        break;
      case 'L':
        addLine(c.p);
        break;
      case 'Q': {
        const auto a = mix(cur, c.c0);
        const auto b = mix(c.c0, c.p);
        const auto mid = mix(a, b);
        out.quad_to(a.x, a.y, mid.x, mid.y);
        out.quad_to(b.x, b.y, c.p.x, c.p.y);
        break;
      }
      case 'C': {
        const auto a = mix(cur, c.c0);
        const auto b = mix(c.c0, c.c1);
        const auto d = mix(c.c1, c.p);
        const auto ab = mix(a, b);
        const auto bd = mix(b, d);
        const auto mid = mix(ab, bd);
        out.cubic_to(a.x, a.y, ab.x, ab.y, mid.x, mid.y);
        out.cubic_to(bd.x, bd.y, d.x, d.y, c.p.x, c.p.y);
        break;
      }
      default:
        if (cur.x != start.x || cur.y != start.y) {
          addLine(start);
        }
        out.close();
    }
    cur = c.type == 'Z' ? start : c.p;
  }
  return out;
}

TestPath run(const TestPath &a,
             const TestPath &b,
             BooleanOperator op,
             bool stitch = true) {
  BooleanOptions opts;
  opts.m_operator = op;
  opts.m_stitch = stitch;
  TestPath result;
  REQUIRE(boolean_op({&a, &b}, opts, &result) == BooleanStatus::Ok);
  return result;
}

int figureCount(const TestPath &path) {
  return int(std::ranges::count(path.cmds, 'M', &TestPath::Cmd::type));
}

int segmentCount(const TestPath &path) {
  return int(std::ranges::count_if(path.cmds, [](const auto &cmd) {
    return cmd.type != 'M' && cmd.type != 'Z';
  }));
}

double area(const Lines &lines) {
  if (lines.empty()) {
    return 0;
  }
  // Relative to a point of the path, for precision
  const auto o = lines.front().first;
  double sum = 0;
  for (const auto &[a, b] : lines) {
    sum += (a.x - o.x) * (b.y - o.y) - (b.x - o.x) * (a.y - o.y);
  }
  return std::abs(sum) / 2;
}

/// Number of lines of `from` that start further than `kMaxDrift` from `to`
int strayCount(const Lines &from, const Lines &to) {
  int strays = 0;
  size_t last = 0;  // The next point is most likely close to the same line
  for (const auto &line : from) {
    size_t tried = 0;
    while (tried < to.size() && !isNear(to[last], line.first, kMaxDrift)) {
      last = (last + 1) % to.size();
      ++tried;
    }
    strays += tried == to.size();
  }
  return strays;
}

/// Around the origin
struct Shape {
  std::string name;
  TestPath path;
};

std::vector<Shape> shapes() {
  TestPath cubics;
  cubics.move_to(-70, -10);
  cubics.cubic_to(-60, -90, 30, -60, 50, -20);
  cubics.cubic_to(80, 30, 20, 30, 10, 60);
  cubics.cubic_to(-20, 100, -80, 60, -70, -10);
  cubics.close();

  TestPath quads;
  quads.move_to(-70, 0);
  quads.quad_to(-60, -80, 20, -60);
  quads.quad_to(90, -30, 60, 40);
  quads.quad_to(0, 90, -70, 0);
  quads.close();

  return {{"circle", circle(0, 0, 80)},
          {"cubics", cubics},
          {"quads", quads},
          {"polygon",
           polygon({{-70, -20}, {10, -65}, {75, -5}, {30, 20}, {5, 70}})}};
}

/// Limits for shapes that almost overlap
struct Limits {
  int segments;  ///< Of the union and of the intersection
  int figures;   ///< Of the others. Slivers, so 0 is best
};

/// Counts depend on how coordinates round, so this tries several positions
void checkCounts(const TestPath &a, const TestPath &b, Limits limits) {
  for (unsigned seed = 1; seed <= 4; ++seed) {
    CAPTURE(seed);
    Random random(seed);
    const auto to = random.point();
    const auto movedA = moved(a, to.x, to.y);
    const auto movedB = moved(b, to.x, to.y);
    for (const bool swap : {false, true}) {
      CAPTURE(swap);
      for (auto op : kOperators) {
        CAPTURE(int(op));
        const auto result =
            swap ? run(movedB, movedA, op) : run(movedA, movedB, op);
        CHECK(allClosed(result));
        if (op == BooleanOperator::Union ||
            op == BooleanOperator::Intersection) {
          CHECK(figureCount(result) == 1);
          CHECK(segmentCount(result) <= limits.segments);
        } else {
          CHECK(figureCount(result) <= limits.figures);
        }
      }
    }
  }
}

/// Compares with the result before joining. `slivers` if the shapes almost
/// overlap, as then parts of the outline may be removed.
void checkSameOutline(const TestPath &a, const TestPath &b, bool slivers) {
  for (auto op : kOperators) {
    CAPTURE(int(op));
    // These have to be fine enough to not matter for the distance. A piece can
    // be as long as a whole curve.
    const auto result = run(a, b, op);
    const auto stitched = flatten(result, 32);
    const auto pieces = flatten(run(a, b, op, false), 64);

    CHECK(strayCount(stitched, pieces) == 0);
    if (!slivers) {
      CHECK(strayCount(pieces, flatten(result, 256)) == 0);
    }
    CHECK(std::abs(area(stitched) - area(pieces)) <=
          kMaxDrift * length(pieces));
  }
}

/// A line, quad or cubic
struct Segment {
  Pt from;
  TestPath::Cmd cmd;
};

std::vector<Segment> segmentsOf(const TestPath &path) {
  std::vector<Segment> out;
  Pt start, cur;
  for (const auto &cmd : path.cmds) {
    if (cmd.type == 'M') {
      start = cur = cmd.p;
      continue;
    }
    const Pt to = cmd.type == 'Z' ? start : cmd.p;
    if (cmd.type != 'Z' || to.x != cur.x || to.y != cur.y) {
      out.push_back(
          {cur, cmd.type == 'Z' ? TestPath::Cmd{'L', {}, {}, to} : cmd});
    }
    cur = to;
  }
  return out;
}

/// Part of a segment between two times
struct Part {
  const Segment *segment;
  double t0 = 0;
  double t1 = 1;

  [[nodiscard]] Pt at(double t) const {
    return pointOn(segment->from, segment->cmd, t);
  }
  [[nodiscard]] double mid() const { return (t0 + t1) / 2; }
};

/// Box around a part. A curve is within an eighth of its largest second
/// derivative of the line between its ends.
struct Box {
  explicit Box(const Part &part) {
    const auto &[from, cmd] = *part.segment;
    auto bend = [](Pt a, Pt b, Pt c) {
      return std::hypot(a.x - 2 * b.x + c.x, a.y - 2 * b.y + c.y);
    };
    double second = 0;
    if (cmd.type == 'Q') {
      second = 2 * bend(from, cmd.c0, cmd.p);
    } else if (cmd.type == 'C') {
      second =
          6 * std::max(bend(from, cmd.c0, cmd.c1), bend(cmd.c0, cmd.c1, cmd.p));
    }
    const double dt = part.t1 - part.t0;
    const double margin = second * dt * dt / 8 + 1e-9;
    const Pt a = part.at(part.t0);
    const Pt b = part.at(part.t1);
    lo = {std::min(a.x, b.x) - margin, std::min(a.y, b.y) - margin};
    hi = {std::max(a.x, b.x) + margin, std::max(a.y, b.y) + margin};
  }
  [[nodiscard]] double size() const {
    return std::max(hi.x - lo.x, hi.y - lo.y);
  }
  [[nodiscard]] bool overlaps(const Box &other) const {
    return lo.x <= other.hi.x && other.lo.x <= hi.x && lo.y <= other.hi.y &&
           other.lo.y <= hi.y;
  }
  Pt lo, hi;
};

void addCrossings(const Part &a, const Part &b, std::vector<Pt> &out) {
  const Box boxA(a);
  const Box boxB(b);
  if (!boxA.overlaps(boxB)) {
    return;
  }
  if (std::max(boxA.size(), boxB.size()) > 1e-4) {
    const bool splitA = boxA.size() >= boxB.size();
    const auto &whole = splitA ? a : b;
    for (const auto &half : {Part{whole.segment, whole.t0, whole.mid()},
                             Part{whole.segment, whole.mid(), whole.t1}}) {
      splitA ? addCrossings(half, b, out) : addCrossings(a, half, out);
    }
    return;
  }
  // As good as straight. Without their ends, so nothing is found twice.
  const Pt p = a.at(a.t0);
  const Pt q = b.at(b.t0);
  const Pt endP = a.at(a.t1);
  const Pt endQ = b.at(b.t1);
  const Pt va{endP.x - p.x, endP.y - p.y};
  const Pt vb{endQ.x - q.x, endQ.y - q.y};
  const double det = va.x * vb.y - va.y * vb.x;
  const double t = ((q.x - p.x) * vb.y - (q.y - p.y) * vb.x) / det;
  const double u = ((q.x - p.x) * va.y - (q.y - p.y) * va.x) / det;
  if (t >= 0 && t < 1 && u >= 0 && u < 1) {
    out.push_back({p.x + t * va.x, p.y + t * va.y});
  }
}

/// Where the original outlines cross. Halves them until they are as good as
/// straight, so this has nothing in common with how the library does it.
std::vector<Pt> exactCrossings(const TestPath &a, const TestPath &b) {
  std::vector<Pt> out;
  const auto segmentsB = segmentsOf(b);
  for (const auto &segmentA : segmentsOf(a)) {
    for (const auto &segmentB : segmentsB) {
      addCrossings({&segmentA}, {&segmentB}, out);
    }
  }
  return out;
}

double distanceToCorner(const TestPath &path, Pt pt) {
  double distance = 1e9;
  for (const auto &cmd : path.cmds) {
    if (cmd.type != 'Z') {
      distance = std::min(distance, std::hypot(cmd.p.x - pt.x, cmd.p.y - pt.y));
    }
  }
  return distance;
}

/// Checks that a result has a corner at each of the two places where the
/// outlines cross, at several angles as it depends on the grid
void checkCorners(const TestPath &a, const TestPath &b, BooleanOperator op) {
  CAPTURE(int(op));
  for (int i = 0; i < 12; ++i) {
    CAPTURE(i);
    // Not on the grid
    const auto turnedA = moved(rotated(a, i * 30 + 1), 0.1234, 0.5678);
    const auto turnedB = moved(rotated(b, i * 30 + 1), 0.1234, 0.5678);
    const auto result = run(turnedA, turnedB, op);
    const auto crossings = exactCrossings(turnedA, turnedB);
    REQUIRE(crossings.size() == 2);
    for (const auto &crossing : crossings) {
      CHECK(distanceToCorner(result, crossing) < 1e-6);
    }
  }
}

}  // namespace

// The limits are a bit above the counts at the time of writing, which are
// noisy.
TEST_CASE("[stitching] number of pieces if shapes almost overlap") {
  for (const auto &[name, shape] : shapes()) {
    CAPTURE(name);

    SUBCASE("same shape") {
      checkCounts(shape, shape, {5, 0});
    }
    SUBCASE("split in the middle") {
      checkCounts(shape, split(shape, 0.5), {10, 0});
    }
    SUBCASE("split elsewhere") {
      checkCounts(shape, split(shape, 0.3), {12, 0});
    }
    SUBCASE("both split") {
      checkCounts(split(shape, 0.3), split(shape, 0.6), {12, 0});
    }
    SUBCASE("moved by much less than a pixel") {
      checkCounts(shape, moved(shape, 1e-4, 0), {6, 0});
    }
    SUBCASE("moved by less than a pixel") {
      checkCounts(shape, moved(shape, 1e-3, 0), {6, 0});
    }
    SUBCASE("moved by a pixel") {
      checkCounts(shape, moved(shape, 1e-2, 0), {6, 1});
    }
    SUBCASE("moved by a few pixels") {
      checkCounts(shape, moved(shape, 0.05, 0), {12, 6});
    }
  }
}

TEST_CASE("[stitching] number of pieces of a circle and a rotated one") {
  const auto shape = circle(0, 0, 80);
  for (double degrees : {1.0, 5.0, 30.0, 45.0}) {
    CAPTURE(degrees);
    checkCounts(shape, rotated(shape, degrees), {12, 0});
  }
}

TEST_CASE("[stitching] joining does not move the outline") {
  for (unsigned seed = 1; seed <= 10; ++seed) {
    CAPTURE(seed);
    Random random(seed);
    SUBCASE("polygons") {
      const auto a = random.polygon(7);
      checkSameOutline(a, random.polygon(7), false);
    }
    SUBCASE("quads") {
      const auto a = random.curves(3, false);
      checkSameOutline(a, random.curves(3, false), false);
    }
    SUBCASE("cubics") {
      const auto a = random.curves(3, true);
      checkSameOutline(a, random.curves(3, true), false);
    }
    SUBCASE("almost the same cubics") {
      const auto a = random.curves(2, true);
      checkSameOutline(a, moved(split(a, 0.3), 0.005, 0), true);
    }
    SUBCASE("almost the same quads") {
      const auto a = random.curves(3, false);
      checkSameOutline(a, rotated(a, 0.005), true);
    }
    SUBCASE("almost the same small cubics") {
      // About 2 units, so 200 pixels
      const auto a = scaled(random.curves(2, true), 0.01);
      checkSameOutline(a, moved(split(a, 0.3), 0.005, 0), true);
    }
  }
}

TEST_CASE("[stitching] a dropped loop does not come back") {
  // Crosses itself, and the loop above the crossing has the opposite winding.
  // The pieces before and after it meet, and are part of the same curve.
  TestPath path;
  path.move_to(0, 0);
  path.cubic_to(150, 100, -50, 100, 100, 0);
  path.close();
  const Pt base{50, 20};
  const Pt loop{50, 60};
  REQUIRE(isInside(flatten(path), base));
  REQUIRE(isInside(flatten(path), loop));

  for (const auto &other : {rect(200, 200, 10, 10), path, moved(path, 0.005, 0),
                            split(path, 0.3)}) {
    int bases = 0;
    int loops = 0;
    for (auto winding :
         {WindingOperator::Positive, WindingOperator::Negative}) {
      BooleanOptions opts;
      opts.m_winding_opA = opts.m_winding_opB = winding;
      TestPath result;
      REQUIRE(boolean_op({&path, &other}, opts, &result) == BooleanStatus::Ok);
      const auto lines = flatten(result);
      CHECK(isInside(lines, base) != isInside(lines, loop));
      bases += isInside(lines, base);
      loops += isInside(lines, loop);
    }
    CHECK(bases == 1);
    CHECK(loops == 1);
  }
}

TEST_CASE("[stitching] thin shapes are kept") {
  // All are 3 pixels wide, which is less than joining may move an outline. But
  // they are what the input looks like, and not a sliver between two shapes.
  TestPath hairpin;
  hairpin.move_to(0, 0);
  hairpin.quad_to(50, 40, 100, 0);
  hairpin.quad_to(50, 39.94, 0, 0);
  hairpin.close();

  const auto far = rect(200, 200, 10, 10);
  for (const auto &shape : {hairpin, rect(0, 0, 100, 0.03),
                            polygon({{0, 0}, {100, 0}, {0, 0.03}})}) {
    const double expectedArea = area(flatten(shape));
    for (auto op : {BooleanOperator::Union, BooleanOperator::Exclusion,
                    BooleanOperator::AWithoutB}) {
      CAPTURE(int(op));
      const auto lines = flatten(run(shape, far, op));
      const double farArea = op == BooleanOperator::AWithoutB ? 0 : 100;
      // Rounding moves both sides by up to half a pixel
      CHECK(std::abs(area(lines) - farArea - expectedArea) < 1.0);
      // The first 10 units of the hairpin are up to a pixel wide. Rounding and
      // flattening may close a part of that.
      CHECK(isNear(lines, {0, 0}, 10));
      CHECK(isNear(lines, {100, 0}, 10));
    }
  }
}

TEST_CASE("[stitching] slivers are only removed if asked to") {
  // Two crescents, each up to 0.03 wide
  const auto a = circle(100, 100, 80);
  const auto b = moved(a, 0.03, 0);
  BooleanOptions opts;
  opts.m_operator = BooleanOperator::Exclusion;

  TestPath result;
  REQUIRE(boolean_op({&a, &b}, opts, &result) == BooleanStatus::Ok);
  CHECK(result.cmds.empty());

  opts.m_remove_slivers = false;
  REQUIRE(boolean_op({&a, &b}, opts, &result) == BooleanStatus::Ok);
  const double expectedArea = 4 * 80 * 0.03;
  CHECK(std::abs(area(flatten(result)) - expectedArea) < 0.2 * expectedArea);
}

TEST_CASE("[stitching] small or thin shapes are not slivers") {
  BooleanOptions keepAll;
  keepAll.m_remove_slivers = false;

  // Whether removing slivers leaves the area as it is
  auto isKept = [&](const TestPath &a, const TestPath &b, BooleanOperator op) {
    TestPath expected;
    keepAll.m_operator = op;
    REQUIRE(boolean_op({&a, &b}, keepAll, &expected) == BooleanStatus::Ok);
    const double expectedArea = area(flatten(expected));
    REQUIRE(expectedArea > 0);
    return std::abs(area(flatten(run(a, b, op))) - expectedArea) <
           1e-6 * expectedArea;
  };

  SUBCASE("small squares") {
    // From 2 pixels, also if there are large figures in the same path
    for (const double size : {0.02, 0.03, 0.04, 0.05, 0.06, 0.1, 0.5}) {
      CAPTURE(size);
      const auto a = rect(10, 10, size, size);
      const auto b = moved(a, size / 2, size / 2);
      auto withLarge = rect(100, 100, 50, 50);
      withLarge.cmds.insert(withLarge.cmds.end(), a.cmds.begin(), a.cmds.end());
      for (auto op : kOperators) {
        CAPTURE(int(op));
        CHECK(isKept(a, b, op));
        CHECK(isKept(withLarge, b, op));
        CHECK(isKept(b, withLarge, op));
      }
    }
  }
  SUBCASE("union of thin strips") {
    // The size of these is large, but the whole union is thin
    const auto a = rect(10, 10, 50, 0.03);
    const auto b = moved(a, 0.01, 0.01);
    CHECK(isKept(a, b, BooleanOperator::Union));
    CHECK(isKept(b, a, BooleanOperator::Union));
  }
}

TEST_CASE("[stitching] rims wider than the tolerance are kept") {
  // Two crescents, each up to 0.2 wide
  const auto a = circle(100, 100, 80);
  const auto b = moved(a, 0.2, 0);
  const double expectedArea = 4 * 80 * 0.2;
  CHECK(std::abs(area(flatten(run(a, b, BooleanOperator::AWithoutB))) -
                 expectedArea / 2) < 0.1 * expectedArea);
  CHECK(std::abs(area(flatten(run(a, b, BooleanOperator::BWithoutA))) -
                 expectedArea / 2) < 0.1 * expectedArea);
}

TEST_CASE("[stitching] corners are where the original curves cross") {
  // y = 100 / 3 is not on the grid
  const auto a = circle(0, 0, 80);
  const auto b = rect(-100, 100.0 / 3, 200, 100);
  // Fine enough that its own error does not matter
  const auto outline = flatten(a, 2000);

  for (const auto op : kOperators) {
    CAPTURE(int(op));
    const auto result = run(a, b, op);
    int cornerCount = 0;
    for (const auto &cmd : result.cmds) {
      if (cmd.type != 'Z' && std::abs(cmd.p.y - 100.0 / 3) < 0.02 &&
          std::abs(cmd.p.x) < 90) {
        ++cornerCount;
        CHECK(std::abs(cmd.p.y - 100.0 / 3) < 1e-6);
        CHECK(isNear(outline, cmd.p, 1e-4));
      }
    }
    CHECK(cornerCount >= 2);
  }
}

TEST_CASE("[stitching] corners are exact if curves cross at a small angle") {
  const auto a = circle(0, 0, 80);
  for (const auto op :
       {BooleanOperator::Union, BooleanOperator::Intersection}) {
    // About 7 and 10 degrees
    for (const double distance : {10, 14}) {
      CAPTURE(distance);
      checkCorners(a, circle(distance, 0, 80), op);
    }
    // About 2 to 9 degrees
    for (const double depth : {0.05, 0.1, 0.3, 1.0}) {
      CAPTURE(depth);
      checkCorners(a, rect(-200, 80 - depth, 400, 100), op);
    }
  }
}

TEST_CASE("[stitching] corners of close crossings are not mixed up") {
  // The closest ones are 0.4 apart. Overlaps this thin are not part of an
  // intersection.
  for (const double radius : {2, 5, 20}) {
    CAPTURE(radius);
    for (const double depth : {0.01, 0.02, 0.05}) {
      CAPTURE(depth);
      checkCorners(circle(0, 0, radius), rect(-200, radius - depth, 400, 100),
                   BooleanOperator::Union);
    }
  }
}

TEST_CASE("[stitching] a tip that was cut off does not come back") {
  // Only the tip is inside of `a`. It is so thin that both of its sides end at
  // the same place on the grid.
  const auto a = rect(-90, -60, 180, 60);
  for (int degrees = 6; degrees <= 11; ++degrees) {
    CAPTURE(degrees);
    const double angle = degrees * std::numbers::pi / 180;
    const Pt tip{0.3 * std::cos(angle), -0.3 * std::sin(angle)};
    const auto b = polygon({{-60 * std::cos(angle), 60 * std::sin(angle)},
                            tip,
                            {tip.x - 20, tip.y + 20 * std::sin(angle) + 4}});
    const auto result = run(moved(a, 0.1234, 0.5678), moved(b, 0.1234, 0.5678),
                            BooleanOperator::BWithoutA);
    CHECK(distanceToCorner(result, {tip.x + 0.1234, tip.y + 0.5678}) > 0.1);
  }
}

TEST_CASE(
    "[stitching] the same for tips between outlines that almost overlap") {
  // `random-almost-equal-3-4513` of the conformance cases. Two edges cross at
  // 0.1 degrees, 0.15 away from the tip.
  const auto a = polygon({{13.293, 13.495},
                          {68.294, 55.446},
                          {63.63, 52.583},
                          {16.172, 70.183},
                          {71.605, 5.328},
                          {98.725, 98.497},
                          {38.423, 50.109},
                          {80.433, 25.187}});
  const auto b = polygon({{13.349, 13.452},
                          {68.29, 55.481},
                          {63.674, 52.564},
                          {16.192, 70.166},
                          {71.651, 5.281},
                          {98.759, 98.514},
                          {38.369, 50.107},
                          {80.447, 25.182}});
  const auto result = run(a, b, BooleanOperator::Exclusion);
  CHECK(distanceToCorner(result, {51.3985, 42.5593}) > 0.1);
}

TEST_CASE("[stitching][random] corners do not move past their neighbors") {
  // Otherwise an edge turns around, and the outline crosses itself there
  for (const bool cubic : {false, true}) {
    CAPTURE(cubic);
    Random random(101);
    for (int i = 0; i < 60; ++i) {
      CAPTURE(i);
      const auto a = random.curves(4, cubic);
      const auto b = random.curves(4, cubic);
      for (const auto op : kOperators) {
        CAPTURE(int(op));
        CHECK(crossingsAtNodes(run(a, b, op), 1e-3) == 0);
      }
    }
  }
}

TEST_CASE("[stitching] corners of the input are kept exactly") {
  const auto a =
      polygon({{0.1234, 0.5678}, {90.4321, 3.8765}, {40.2468, 80.1357}});
  const auto result = run(a, rect(200, 200, 10, 10), BooleanOperator::Union);
  for (const auto &cmd : a.cmds) {
    if (cmd.type != 'Z') {
      CHECK(std::ranges::any_of(result.cmds, [&](const auto &c) {
        return c.type != 'Z' && c.p.x == cmd.p.x && c.p.y == cmd.p.y;
      }));
    }
  }
}

TEST_CASE("[stitching] a piece is cut out of its shape without notches") {
  // If the corners of the piece are only almost on the outline of the shape,
  // the rest may run past them and back
  const auto whole = circle(0, 0, 80);
  int notchCount = 0;
  for (int i = 0; i < 60; ++i) {
    const auto cutter = rotated(rect(10, -30, 100, 50), i * 6 + 1);
    const auto piece = run(whole, cutter, BooleanOperator::Intersection);
    const auto rest = run(whole, piece, BooleanOperator::AWithoutB);
    const auto expected = run(whole, cutter, BooleanOperator::AWithoutB);
    if (length(flatten(rest)) > length(flatten(expected)) + 0.2) {
      ++notchCount;
    }
  }
  CHECK(notchCount <= (kSplitCurvesAtVertices ? 0 : 3));
}
