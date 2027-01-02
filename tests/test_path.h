// Copyright (C) 2026 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

/// Shapes, and helpers to check results of the public `boolean_op`

#pragma once

#include "flbool/fl_boolean_op.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <numbers>
#include <random>
#include <utility>
#include <vector>

namespace flbool::test {

struct Pt {
  double x = 0;
  double y = 0;
};

/// Records commands, so it can be used both as input and as output
struct TestPath : IPathSource, IPathSink {
  struct Cmd {
    char type;
    Pt c0;
    Pt c1;
    Pt p;
    double w = 1;  ///< Only for conics
  };

  void move_to(double x, double y) override {
    cmds.push_back({'M', {}, {}, {x, y}});
  }
  void line_to(double x, double y) override {
    cmds.push_back({'L', {}, {}, {x, y}});
  }
  void quad_to(double c0x, double c0y, double x, double y) override {
    cmds.push_back({'Q', {c0x, c0y}, {}, {x, y}});
  }
  void cubic_to(double c0x,
                double c0y,
                double c1x,
                double c1y,
                double x,
                double y) override {
    cmds.push_back({'C', {c0x, c0y}, {c1x, c1y}, {x, y}});
  }
  void conic_to(double c0x,
                double c0y,
                double x,
                double y,
                double weight) override {
    cmds.push_back({'W', {c0x, c0y}, {}, {x, y}, weight});
  }
  void close() override { cmds.push_back({'Z', {}, {}, {}}); }

  void stream_to(IPathSink &sink) const override {
    for (const auto &c : cmds) {
      switch (c.type) {
        case 'M':
          sink.move_to(c.p.x, c.p.y);
          break;
        case 'L':
          sink.line_to(c.p.x, c.p.y);
          break;
        case 'Q':
          sink.quad_to(c.c0.x, c.c0.y, c.p.x, c.p.y);
          break;
        case 'C':
          sink.cubic_to(c.c0.x, c.c0.y, c.c1.x, c.c1.y, c.p.x, c.p.y);
          break;
        case 'W':
          sink.conic_to(c.c0.x, c.c0.y, c.p.x, c.p.y, c.w);
          break;
        default:
          sink.close();
      }
    }
  }

  std::vector<Cmd> cmds;
};

using Lines = std::vector<std::pair<Pt, Pt>>;

/// Point of the line or curve that `cmd` draws
inline Pt pointOn(Pt from, const TestPath::Cmd &cmd, double t) {
  const double m = 1 - t;
  auto eval = [&](double p0, double p1, double p2, double p3) {
    switch (cmd.type) {
      case 'Q':
        return m * m * p0 + 2 * m * t * p1 + t * t * p3;
      case 'C':
        return m * m * m * p0 + 3 * m * m * t * p1 + 3 * m * t * t * p2 +
               t * t * t * p3;
      case 'W':
        return (m * m * p0 + 2 * m * t * cmd.w * p1 + t * t * p3) /
               (m * m + 2 * m * t * cmd.w + t * t);
      default:
        return m * p0 + t * p3;
    }
  };
  return {eval(from.x, cmd.c0.x, cmd.c1.x, cmd.p.x),
          eval(from.y, cmd.c0.y, cmd.c1.y, cmd.p.y)};
}

/// Flattens path. Open figures are implicitly closed, unless `closeOpen` is
/// false.
inline Lines flatten(const TestPath &path,
                     int steps = 64,
                     bool closeOpen = true) {
  Lines out;
  Pt start, cur;

  auto closeFigure = [&] {
    if (start.x != cur.x || start.y != cur.y) {
      out.push_back({cur, start});
    }
    cur = start;
  };

  for (const auto &c : path.cmds) {
    switch (c.type) {
      case 'M':
        if (closeOpen) {
          closeFigure();
        }
        start = cur = c.p;
        break;
      case 'L':
        out.push_back({cur, c.p});
        cur = c.p;
        break;
      case 'Z':
        closeFigure();
        break;
      default: {
        const Pt from = cur;
        for (int i = 1; i <= steps; ++i) {
          const Pt next = pointOn(from, c, double(i) / steps);
          out.push_back({cur, next});
          cur = next;
        }
        cur = c.p;
      }
    }
  }
  if (closeOpen) {
    closeFigure();
  }
  return out;
}

inline double length(const Lines &lines) {
  double sum = 0;
  for (const auto &[a, b] : lines) {
    sum += std::hypot(b.x - a.x, b.y - a.y);
  }
  return sum;
}

inline bool isInside(const Lines &lines,
                     Pt q,
                     WindingOperator op = WindingOperator::NonZero) {
  int winding = 0;
  for (const auto &[a, b] : lines) {
    const double cross = (b.x - a.x) * (q.y - a.y) - (b.y - a.y) * (q.x - a.x);
    if (a.y <= q.y && b.y > q.y && cross > 0) {
      ++winding;
    } else if (a.y > q.y && b.y <= q.y && cross < 0) {
      --winding;
    }
  }
  switch (op) {
    case WindingOperator::NonZero:
      return winding != 0;
    case WindingOperator::EvenOdd:
      return winding % 2 != 0;
    case WindingOperator::Positive:
      return winding > 0;
    case WindingOperator::Negative:
      return winding < 0;
  }
  return false;
}

inline bool isNear(const std::pair<Pt, Pt> &line, Pt q, double maxDist) {
  const auto &[a, b] = line;
  const double dx = b.x - a.x;
  const double dy = b.y - a.y;
  const double lenSq = dx * dx + dy * dy;
  double t = lenSq > 0 ? ((q.x - a.x) * dx + (q.y - a.y) * dy) / lenSq : 0;
  t = std::clamp(t, 0.0, 1.0);
  return std::hypot(a.x + t * dx - q.x, a.y + t * dy - q.y) < maxDist;
}

inline bool isNear(const Lines &lines, Pt q, double maxDist) {
  return std::ranges::any_of(
      lines, [&](const auto &line) { return isNear(line, q, maxDist); });
}

inline bool expected(bool a, bool b, BooleanOperator op) {
  switch (op) {
    case BooleanOperator::Union:
      return a || b;
    case BooleanOperator::Intersection:
      return a && b;
    case BooleanOperator::Exclusion:
      return a != b;
    case BooleanOperator::AWithoutB:
      return a && !b;
    case BooleanOperator::BWithoutA:
      return b && !a;
  }
  return false;
}

inline constexpr BooleanOperator kOperators[] = {
    BooleanOperator::Union, BooleanOperator::Intersection,
    BooleanOperator::Exclusion, BooleanOperator::AWithoutB,
    BooleanOperator::BWithoutA};

inline TestPath scaled(TestPath path, double scale) {
  for (auto &cmd : path.cmds) {
    for (Pt *p : {&cmd.c0, &cmd.c1, &cmd.p}) {
      *p = {p->x * scale, p->y * scale};
    }
  }
  return path;
}

/// Worst percentage, over all operators, of sample points that are on the wrong
/// side. Points within `skip` of an input edge are skipped.
///
/// The operation itself is done at `scale`, including its tolerances.
inline double worstError(const TestPath &a,
                         const TestPath &b,
                         BooleanOptions opts = {},
                         double skip = 0.5,
                         double scale = 1.0) {
  const auto scaledA = scaled(a, scale);
  const auto scaledB = scaled(b, scale);
  // The flatten tolerance is relative to the snap rounding one
  opts.m_snap_round_tolerance *= scale;
  opts.m_simplify_tolerance *= scale;
  opts.m_split_quad_tolerance *= scale;

  const auto linesA = flatten(a);
  const auto linesB = flatten(b);

  Pt lo{1e9, 1e9}, hi{-1e9, -1e9};
  for (const auto *lines : {&linesA, &linesB}) {
    for (const auto &line : *lines) {
      lo = {std::min(lo.x, line.first.x), std::min(lo.y, line.first.y)};
      hi = {std::max(hi.x, line.first.x), std::max(hi.y, line.first.y)};
    }
  }

  struct Sample {
    Pt p;
    bool inA;
    bool inB;
  };
  std::vector<Sample> samples;
  // Raw engine output, as distributions differ between standard libraries
  std::mt19937 rng(1);
  auto unit = [&rng] { return double(rng()) / double(std::mt19937::max()); };
  for (int i = 0; i < 1000; ++i) {
    const double x = std::lerp(lo.x - 5, hi.x + 5, unit());
    const double y = std::lerp(lo.y - 5, hi.y + 5, unit());
    const Pt p{x, y};
    if (!isNear(linesA, p, skip) && !isNear(linesB, p, skip)) {
      samples.push_back({p, isInside(linesA, p, opts.m_winding_opA),
                         isInside(linesB, p, opts.m_winding_opB)});
    }
  }
  REQUIRE(!samples.empty());

  double worst = 0;
  for (auto op : kOperators) {
    opts.m_operator = op;
    TestPath result;
    REQUIRE(boolean_op({&scaledA, &scaledB}, opts, &result) ==
            BooleanStatus::Ok);
    const auto lines = flatten(scaled(result, 1.0 / scale));
    const auto bad = std::ranges::count_if(samples, [&](const Sample &s) {
      return isInside(lines, s.p) != expected(s.inA, s.inB, op);
    });
    worst = std::max(worst, 100.0 * double(bad) / double(samples.size()));
  }
  return worst;
}

inline TestPath run(const TestPath &a,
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

inline TestPath polygon(const std::vector<Pt> &pts) {
  TestPath path;
  path.move_to(pts[0].x, pts[0].y);
  for (size_t i = 1; i < pts.size(); ++i) {
    path.line_to(pts[i].x, pts[i].y);
  }
  path.close();
  return path;
}

inline TestPath rect(double x, double y, double w, double h) {
  return polygon({{x, y}, {x + w, y}, {x + w, y + h}, {x, y + h}});
}

inline TestPath circle(double x, double y, double r) {
  const double k = 0.5522847498 * r;
  TestPath p;
  p.move_to(x + r, y);
  p.cubic_to(x + r, y + k, x + k, y + r, x, y + r);
  p.cubic_to(x - k, y + r, x - r, y + k, x - r, y);
  p.cubic_to(x - r, y - k, x - k, y - r, x, y - r);
  p.cubic_to(x + k, y - r, x + r, y - k, x + r, y);
  p.close();
  return p;
}

/// Exact circle made of conics, which starts at an angle
inline TestPath conicCircle(double x, double y, double r, double angle = 0) {
  constexpr int kArcs = 4;
  const double step = 2 * std::numbers::pi / kArcs;
  const double weight = std::cos(step / 2);
  auto at = [&](double index, double radius) {
    const double a = angle + index * step;
    return Pt{x + radius * std::cos(a), y + radius * std::sin(a)};
  };
  TestPath p;
  const auto start = at(0, r);
  p.move_to(start.x, start.y);
  for (int i = 0; i < kArcs; ++i) {
    const auto c = at(i + 0.5, r / weight);
    const auto to = i + 1 < kArcs ? at(i + 1, r) : start;
    p.conic_to(c.x, c.y, to.x, to.y, weight);
  }
  p.close();
  return p;
}

/// The part of the quad or cubic that `cmd` draws between two times. Goes
/// backwards if `t1 < t0`.
inline std::pair<Pt, TestPath::Cmd> partOf(Pt from,
                                           const TestPath::Cmd &cmd,
                                           double t0,
                                           double t1) {
  // De Casteljau with another time for every step
  auto at = [&](std::vector<double> times) {
    std::vector<Pt> pts{from, cmd.c0};
    if (cmd.type == 'C') {
      pts.push_back(cmd.c1);
    }
    pts.push_back(cmd.p);
    for (const double t : times) {
      for (size_t i = 0; i + 1 < pts.size(); ++i) {
        pts[i] = {std::lerp(pts[i].x, pts[i + 1].x, t),
                  std::lerp(pts[i].y, pts[i + 1].y, t)};
      }
      pts.pop_back();
    }
    return pts.front();
  };
  if (cmd.type == 'C') {
    return {at({t0, t0, t0}),
            {'C', at({t0, t0, t1}), at({t0, t1, t1}), at({t1, t1, t1})}};
  }
  return {at({t0, t0}), {'Q', at({t0, t1}), {}, at({t1, t1})}};
}

/// Goes from `t0` to `t1` along a curve that starts at the origin
inline TestPath openSlice(const TestPath::Cmd &curve, double t0, double t1) {
  const auto [from, part] = partOf({}, curve, t0, t1);
  TestPath path;
  path.move_to(from.x, from.y);
  path.cmds.push_back(part);
  return path;
}

/// The same, and back over `corner`
inline TestPath slice(const TestPath::Cmd &curve,
                      double t0,
                      double t1,
                      Pt corner) {
  auto path = openSlice(curve, t0, t1);
  path.line_to(corner.x, corner.y);
  path.close();
  return path;
}

/// The same closed figure in the other direction
inline TestPath reversed(const TestPath &path) {
  TestPath result;
  for (size_t i = path.cmds.size(); i-- > 1;) {
    auto cmd = path.cmds[i];
    if (cmd.type == 'Z') {
      const auto &end = path.cmds[i - 1].p;
      result.move_to(end.x, end.y);
      continue;
    }
    if (cmd.type == 'C') {
      std::swap(cmd.c0, cmd.c1);
    }
    cmd.p = path.cmds[i - 1].p;
    result.cmds.push_back(cmd);
  }
  result.close();
  return result;
}

/// The same path, with every quad and cubic divided at `t`
inline TestPath divided(const TestPath &path, double t) {
  TestPath result;
  Pt from;
  for (const auto &cmd : path.cmds) {
    if (cmd.type == 'Q' || cmd.type == 'C') {
      result.cmds.push_back(partOf(from, cmd, 0, t).second);
      result.cmds.push_back(partOf(from, cmd, t, 1).second);
      result.cmds.back().p = cmd.p;  // Without rounding errors
    } else {
      result.cmds.push_back(cmd);
    }
    from = cmd.p;
  }
  return result;
}

struct Random {
  explicit Random(unsigned seed) : rng(seed) {}

  double between(double lo, double hi) {
    return lo + (hi - lo) * (double(rng()) / double(std::mt19937::max()));
  }
  Pt point() {
    const double x = between(0, 200);
    const double y = between(0, 200);
    return {x, y};
  }
  /// `grid` > 0 snaps points to multiples of it, for shared points and edges
  TestPath polygon(int count, double grid = 0) {
    std::vector<Pt> pts;
    for (int i = 0; i < count; ++i) {
      auto p = point();
      if (grid > 0) {
        p = {std::round(p.x / grid) * grid, std::round(p.y / grid) * grid};
      }
      pts.push_back(p);
    }
    return test::polygon(pts);
  }
  TestPath circle() {
    const auto c = point();
    return test::circle(c.x, c.y, between(20, 90));
  }
  TestPath curves(int count, bool cubic) {
    TestPath path;
    const auto start = point();
    path.move_to(start.x, start.y);
    for (int i = 0; i < count; ++i) {
      const auto c0 = point();
      const auto c1 = point();
      const auto to = i + 1 < count ? point() : start;
      if (cubic) {
        path.cubic_to(c0.x, c0.y, c1.x, c1.y, to.x, to.y);
      } else {
        path.quad_to(c0.x, c0.y, to.x, to.y);
      }
    }
    path.close();
    return path;
  }

  std::mt19937 rng;
};

/// Whether every figure ends with a close, which is only written if it ends
/// where it started
inline bool allClosed(const TestPath &path) {
  for (size_t i = 0; i < path.cmds.size(); ++i) {
    const bool isLast =
        i + 1 == path.cmds.size() || path.cmds[i + 1].type == 'M';
    if (isLast && path.cmds[i].type != 'Z') {
      return false;
    }
  }
  return true;
}

/// Number of points where figures cross themselves or each other. Only looks at
/// points that they share, not at crossings within curves.
///
/// Directions are taken from the first place on a curve that is over `distance`
/// away, as control points can be too close to the end. Shorter curves are
/// skipped.
inline int crossingsAtNodes(const TestPath &path, double distance) {
  struct Pass {
    double in;
    double out;
  };
  std::map<std::pair<double, double>, std::vector<Pass>> nodes;

  auto addFigure = [&](const std::vector<Lines> &curves) {
    for (size_t i = 0; i < curves.size(); ++i) {
      const auto &in = curves[i];
      const auto &out = curves[(i + 1) % curves.size()];
      const Pt node = in.back().second;
      auto angleTo = [node](Pt p) {
        return std::atan2(p.y - node.y, p.x - node.x);
      };
      auto isFar = [&](Pt p) {
        return std::hypot(p.x - node.x, p.y - node.y) > distance;
      };
      const auto from =
          std::find_if(in.rbegin(), in.rend(),
                       [&](const auto &l) { return isFar(l.first); });
      const auto to = std::find_if(out.begin(), out.end(), [&](const auto &l) {
        return isFar(l.second);
      });
      if (from != in.rend() && to != out.end()) {
        nodes[{node.x, node.y}].push_back(
            {angleTo(from->first), angleTo(to->second)});
      }
    }
  };

  std::vector<Lines> figure;
  Pt cur;
  for (const auto &cmd : path.cmds) {
    if (cmd.type == 'M') {
      addFigure(figure);
      figure.clear();
      cur = cmd.p;
    } else if (cmd.type != 'Z') {
      // The move and close add nothing else, results are closed already
      TestPath curve;
      curve.move_to(cur.x, cur.y);
      curve.cmds.push_back(cmd);
      auto lines = flatten(curve);
      if (cur.x != cmd.p.x || cur.y != cmd.p.y) {
        lines.pop_back();  // Implicit close
      }
      figure.push_back(std::move(lines));
      cur = cmd.p;
    }
  }
  addFigure(figure);

  int count = 0;
  for (const auto &[node, passes] : nodes) {
    bool isCrossed = false;
    for (size_t i = 0; i < passes.size(); ++i) {
      const auto [lo, hi] = std::minmax(passes[i].in, passes[i].out);
      auto isBetween = [lo = lo, hi = hi](double angle) {
        return angle > lo && angle < hi;
      };
      for (size_t j = 0; j < i; ++j) {
        isCrossed |= isBetween(passes[j].in) != isBetween(passes[j].out);
      }
    }
    count += isCrossed;
  }
  return count;
}

}  // namespace flbool::test
