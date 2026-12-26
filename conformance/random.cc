// Copyright (C) 2026 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

/// Random cases of the kinds that tend to be hard. Uniformly random paths are
/// mostly easy, so most of these have edges that are shared, or almost so.

#include "boolcases.h"

#include <cmath>
#include <format>
#include <random>
#include <utility>

namespace boolcases {

namespace {

constexpr double kSize = 100;

struct Generator {
  explicit Generator(uint64_t seed) : engine(seed) {}

  // The distributions of the standard library differ between platforms

  double real(double min, double max) {
    return std::lerp(min, max, double(engine() >> 11) * 0x1p-53);
  }
  int integer(int min, int max) {
    return min + int(engine() % uint64_t(max - min + 1));
  }

  /// Three decimals, so that points are easy to read and often on the border
  /// between two pixels of a decimal grid
  static double rounded(double v) { return std::round(v * 1000) / 1000; }
  static Pt rounded(Pt p) { return {rounded(p.x), rounded(p.y)}; }

  Pt point() { return rounded({real(0, kSize), real(0, kSize)}); }
  Pt grid_point(int step) {
    const int last = int(kSize) / step;
    return {double(integer(0, last) * step), double(integer(0, last) * step)};
  }
  std::vector<Pt> points(int count) {
    std::vector<Pt> out;
    for (int i = 0; i < count; ++i) {
      out.push_back(point());
    }
    return out;
  }

  std::mt19937_64 engine;
};

Cmd move(Pt p) {
  return {'M', {}, {}, p};
}
Cmd line(Pt p) {
  return {'L', {}, {}, p};
}
Cmd quad(Pt c, Pt p) {
  return {'Q', c, {}, p};
}
Cmd cubic(Pt c0, Pt c1, Pt p) {
  return {'C', c0, c1, p};
}
const Cmd kClose{'Z', {}, {}, {}};

Path polygon(const std::vector<Pt> &points) {
  Path out;
  for (const auto &p : points) {
    out.push_back(out.empty() ? move(p) : line(p));
  }
  out.push_back(kClose);
  return out;
}

Pt lerp(Pt a, Pt b, double t) {
  return {std::lerp(a.x, b.x, t), std::lerp(a.y, b.y, t)};
}

/// Figure of lines, quads and cubics, with points from `next`. Short, as
/// checking many curves is slow.
template <typename Fn>
Path mixed_figure(Generator &g, Fn next) {
  Path out{move(next())};
  for (int i = g.integer(1, 3); i > 0; --i) {
    const int type = g.integer(0, 3);
    if (type == 0) {
      out.push_back(line(next()));
    } else if (type == 1) {
      const Pt c = next();
      out.push_back(quad(c, next()));
    } else {
      const Pt c0 = next();
      const Pt c1 = next();
      out.push_back(cubic(c0, c1, next()));
    }
  }
  out.push_back(kClose);
  return out;
}

void make_polygons(Generator &g, Case &c) {
  c.a = polygon(g.points(g.integer(3, 12)));
  c.b = polygon(g.points(g.integer(3, 12)));
}

/// Many shared points, and edges on the same line
void make_grid(Generator &g, Case &c) {
  for (auto *path : {&c.a, &c.b}) {
    std::vector<Pt> points;
    for (int i = g.integer(3, 9); i > 0; --i) {
      points.push_back(g.grid_point(10));
    }
    *path = polygon(points);
  }
}

void make_curves(Generator &g, Case &c) {
  c.a = mixed_figure(g, [&g] { return g.point(); });
  c.b = mixed_figure(g, [&g] { return g.point(); });
}

/// Control points on a coarse grid, so curves are often straight or symmetric
void make_grid_curves(Generator &g, Case &c) {
  c.a = mixed_figure(g, [&g] { return g.grid_point(20); });
  c.b = mixed_figure(g, [&g] { return g.grid_point(20); });
}

/// Both have the same points, but those of b are moved by up to `distance`
void make_almost_equal(Generator &g, Case &c) {
  const double distance = std::pow(10, g.real(-3, -1));
  c.a = g.integer(0, 1) ? polygon(g.points(g.integer(3, 8)))
                        : mixed_figure(g, [&g] { return g.point(); });
  c.b = c.a;
  auto moved = [&](Pt p) {
    return g.rounded(Pt{p.x + g.real(-distance, distance),
                        p.y + g.real(-distance, distance)});
  };
  for (auto &cmd : c.b) {
    cmd.c0 = moved(cmd.c0);
    cmd.c1 = moved(cmd.c1);
    cmd.p = moved(cmd.p);
  }
}

/// All points have 5 as their third decimal, and those of b may be one less
void make_half_steps(Generator &g, Case &c) {
  auto half = [&g] {
    return g.rounded(std::floor(g.real(0, kSize) * 100) / 100 + 0.005);
  };
  std::vector<Pt> a, b;
  for (int i = g.integer(3, 6); i > 0; --i) {
    a.push_back({half(), half()});
    b.push_back(g.rounded(Pt{a.back().x - g.integer(0, 1) * 0.001,
                             a.back().y - g.integer(0, 1) * 0.001}));
  }
  c.a = polygon(a);
  c.b = polygon(b);
}

/// A curve of b is a part of one of a, in either direction
void make_shared_curve(Generator &g, Case &c) {
  std::vector<Pt> p = g.points(4);
  c.a = {move(p[0]), cubic(p[1], p[2], p[3]), line(g.point()), kClose};

  // De Casteljau: cut off the end, and then the start
  const double end = g.real(0.5, 1);
  const double start = g.real(0, 0.8);
  for (size_t n = 1; n < 4; ++n) {
    for (size_t i = 3; i >= n; --i) {
      p[i] = lerp(p[i - 1], p[i], end);
    }
  }
  for (size_t n = 3; n > 0; --n) {
    for (size_t i = 0; i < n; ++i) {
      p[i] = lerp(p[i], p[i + 1], start);
    }
  }
  if (g.integer(0, 1)) {
    std::swap(p[0], p[3]);
    std::swap(p[1], p[2]);
  }
  c.b = {move(p[0]), cubic(p[1], p[2], p[3]), line(g.point()), kClose};
}

/// Thin triangles that all have a corner in the same point
void make_fan(Generator &g, Case &c) {
  const Pt center{kSize / 2, kSize / 2};
  for (int i = g.integer(4, 20); i > 0; --i) {
    const double angle = g.real(0, 7);
    const double width = g.real(0.001, 0.2);
    const double radius = g.real(10, 70);
    auto at = [&](double t) {
      return g.rounded(
          Pt{center.x + radius * std::cos(t), center.y + radius * std::sin(t)});
    };
    const auto figure = polygon({center, at(angle), at(angle + width)});
    auto &path = i % 2 ? c.a : c.b;
    path.insert(path.end(), figure.begin(), figure.end());
  }
}

/// Far from the origin compared to its size
void make_far(Generator &g, Case &c) {
  make_polygons(g, c);
  const double offset = std::round(std::pow(10, g.real(4, 7)));
  for (auto *path : {&c.a, &c.b}) {
    for (auto &cmd : *path) {
      cmd.p.x += offset;
      cmd.p.y -= offset;
    }
  }
}

struct Kind {
  std::string_view name;
  void (*make)(Generator &, Case &);
};

constexpr std::array kKinds = {
    Kind{"polygons", make_polygons},
    Kind{"grid", make_grid},
    Kind{"curves", make_curves},
    Kind{"grid-curves", make_grid_curves},
    Kind{"almost-equal", make_almost_equal},
    Kind{"half-steps", make_half_steps},
    Kind{"shared-curve", make_shared_curve},
    Kind{"fan", make_fan},
    Kind{"far", make_far},
};

}  // namespace

std::vector<Case> random_cases(uint64_t seed, int count) {
  Generator g(seed);
  std::vector<Case> out;
  for (int i = 0; i < count; ++i) {
    const auto &kind = kKinds[size_t(i) % kKinds.size()];
    Case c;
    c.name = std::format("random-{}-{}-{}", kind.name, seed, i);
    c.file = std::format("random {}", kind.name);
    c.fill_a = g.integer(0, 1) ? Fill::NonZero : Fill::EvenOdd;
    c.fill_b = g.integer(0, 1) ? Fill::NonZero : Fill::EvenOdd;
    kind.make(g, c);
    out.push_back(std::move(c));
  }
  return out;
}

}  // namespace boolcases
