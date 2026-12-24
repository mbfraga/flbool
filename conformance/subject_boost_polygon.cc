// Copyright (C) 2026 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

/// Runs the cases against Boost.Polygon, which works on integer polygons.
/// Curves are flattened here.

#include "boolcases.h"

#include <boost/polygon/polygon.hpp>

#include <algorithm>
#include <cmath>

using namespace boolcases;
namespace bp = boost::polygon;

namespace {

using Set = bp::polygon_set_data<int>;
using Point = bp::point_data<int>;

/// `direction` decides which figures count as positive
void insert(Set &set,
            const Path &path,
            double unit,
            bp::direction_1d direction) {
  std::vector<Point> figure;
  Pt start, cur;

  auto add = [&](Pt p) {
    figure.emplace_back(int(std::lround(p.x / unit)),
                        int(std::lround(p.y / unit)));
  };
  auto flush = [&] {
    if (figure.size() > 2) {
      set.insert_vertex_sequence(figure.begin(), figure.end(), direction,
                                 false);
    }
    figure.clear();
  };

  for (const auto &c : path) {
    if (c.type == 'M' || c.type == 'Z') {
      flush();
      start = cur = c.type == 'M' ? c.p : start;
      add(cur);
      continue;
    }
    constexpr int kSteps = 100;
    for (int i = 1; c.type != 'L' && i < kSteps; ++i) {
      const double t = double(i) / kSteps;
      auto mix = [t](Pt a, Pt b) {
        return Pt{std::lerp(a.x, b.x, t), std::lerp(a.y, b.y, t)};
      };
      auto quad = [&](Pt a, Pt b, Pt d) { return mix(mix(a, b), mix(b, d)); };
      add(c.type == 'Q' ? quad(cur, c.c0, c.p)
                        : mix(quad(cur, c.c0, c.c1), quad(c.c0, c.c1, c.p)));
    }
    cur = c.p;
    add(cur);
  }
  flush();
}

Set region(const Path &path, Fill fill, double unit) {
  Set positive, negative;
  switch (fill) {
    case Fill::Positive:
      insert(positive, path, unit, bp::COUNTERCLOCKWISE);
      return positive;
    case Fill::Negative:
      insert(negative, path, unit, bp::CLOCKWISE);
      return negative;
    case Fill::NonZero: {
      insert(positive, path, unit, bp::COUNTERCLOCKWISE);
      insert(negative, path, unit, bp::CLOCKWISE);
      positive.clean();
      negative.clean();
      using namespace bp::operators;
      return Set(positive | negative);
    }
    case Fill::EvenOdd:
      break;
  }
  throw Unsupported("Boost.Polygon has no even-odd rule");
}

std::optional<Path> run(const Case &c, Op op) {
  double extent = c.tolerance;
  for (const auto *path : {&c.a, &c.b}) {
    for (const auto &cmd : *path) {
      extent = std::max({extent, std::abs(cmd.p.x), std::abs(cmd.p.y)});
    }
  }
  // Leaves room for control points, and for the library's own arithmetic
  const double unit = std::max(c.tolerance / 100, extent / (1 << 28));

  const Set a = region(c.a, c.fill_a, unit);
  const Set b = region(c.b, c.fill_b, unit);
  Set out;
  {
    using namespace bp::operators;
    switch (op) {
      case Op::Union:
        out = a | b;
        break;
      case Op::Intersection:
        out = a & b;
        break;
      case Op::Xor:
        out = a ^ b;
        break;
      case Op::AMinusB:
        out = a - b;
        break;
      case Op::BMinusA:
        out = b - a;
        break;
    }
  }

  Path path;
  auto append = [&path, unit](auto begin, auto end) {
    char type = 'M';
    for (auto it = begin; it != end; ++it) {
      path.push_back({type, {}, {}, {it->x() * unit, it->y() * unit}});
      type = 'L';
    }
    path.push_back({'Z', {}, {}, {}});
  };
  std::vector<bp::polygon_with_holes_data<int>> polygons;
  out.get(polygons);
  for (const auto &polygon : polygons) {
    append(polygon.begin(), polygon.end());
    for (auto hole = polygon.begin_holes(); hole != polygon.end_holes();
         ++hole) {
      append(hole->begin(), hole->end());
    }
  }
  return path;
}

}  // namespace

int main(int argc, char **argv) {
  // Holes run in the opposite direction, so either rule works
  return run_main(argc, argv, {"Boost.Polygon", Fill::NonZero, run});
}
