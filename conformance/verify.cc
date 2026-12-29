// Copyright (C) 2026 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

/// Compares regions with a scanline sweep over all edges of the inputs and the
/// result. Between two consecutive "interesting" heights (vertices and
/// crossings) no edges cross, so the plane is a set of trapezoids that are
/// either fully inside or fully outside of each path. Nothing is sampled, so
/// small errors are not missed by chance.
///
/// This is intentionally brute force: it should be obviously correct, and share
/// no approach with the libraries it judges.

#include "boolcases.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <span>

namespace boolcases {

namespace {

struct Edge {
  Pt p0;  ///< Lowest y
  Pt p1;
  int winding;  ///< Change when crossed from left to right
  int path;     ///< 0: a, 1: b, 2: result

  double x_at(double y) const {
    if (y <= p0.y) {
      return p0.x;
    }
    if (y >= p1.y) {
      return p1.x;
    }
    return std::lerp(p0.x, p1.x, (y - p0.y) / (p1.y - p0.y));
  }
};

struct Segment {
  Pt p0;
  Pt p1;
};

/// Figures are implicitly closed, as they are when filling
std::vector<Segment> flatten(const Path &path, double max_error) {
  std::vector<Segment> out;
  Pt start, cur;

  auto line_to = [&](Pt p) {
    if (p.x != cur.x || p.y != cur.y) {
      out.push_back({cur, p});
    }
    cur = p;
  };

  for (const auto &c : path) {
    if (c.type == 'M') {
      line_to(start);
      start = cur = c.p;
    } else if (c.type == 'L') {
      line_to(c.p);
    } else if (c.type == 'Z') {
      line_to(start);
    } else {
      const bool cubic = c.type == 'C';
      const Pt from = cur;
      // Chord error is at most |second derivative| / (8 n^2)
      auto bend = [](Pt a, Pt b, Pt d) {
        return std::hypot(a.x - 2 * b.x + d.x, a.y - 2 * b.y + d.y);
      };
      const double second =
          cubic ? 6 * std::max(bend(from, c.c0, c.c1), bend(c.c0, c.c1, c.p))
                : 2 * bend(from, c.c0, c.p);
      const double wanted = std::sqrt(second / (8 * max_error));
      // Many lines are slow to check, so very large curves have fewer. The
      // error is at most 10 times as large then, a fifth of the tolerance.
      const double limit = std::max(2000.0, wanted / std::sqrt(10.0));
      const int steps = int(std::ceil(std::clamp(wanted, 1.0, limit)));
      for (int i = 1; i < steps; ++i) {
        const double t = double(i) / steps;
        const double m = 1 - t;
        auto eval = [&](double p0, double p1, double p2, double p3) {
          return cubic ? m * m * m * p0 + 3 * m * m * t * p1 +
                             3 * m * t * t * p2 + t * t * t * p3
                       : m * m * p0 + 2 * m * t * p1 + t * t * p3;
        };
        line_to({eval(from.x, c.c0.x, c.c1.x, c.p.x),
                 eval(from.y, c.c0.y, c.c1.y, c.p.y)});
      }
      line_to(c.p);
    }
  }
  line_to(start);
  return out;
}

double distance(const Segment &s, Pt q) {
  const double dx = s.p1.x - s.p0.x;
  const double dy = s.p1.y - s.p0.y;
  const double len_sq = dx * dx + dy * dy;
  const double t =
      len_sq > 0
          ? std::clamp(((q.x - s.p0.x) * dx + (q.y - s.p0.y) * dy) / len_sq,
                       0.0, 1.0)
          : 0;
  return std::hypot(s.p0.x + t * dx - q.x, s.p0.y + t * dy - q.y);
}

double distance(std::span<const Segment> segments, Pt q) {
  double best = std::numeric_limits<double>::infinity();
  for (const auto &s : segments) {
    best = std::min(best, distance(s, q));
  }
  return best;
}

/// Finds out if points are within `tolerance` of any segment. Consecutive
/// points tend to be close to the same segment, so that one is tried first.
struct Nearby {
  std::span<const Segment> segments;
  double tolerance;
  size_t last = 0;

  bool contains(Pt q) {
    for (size_t i = 0; i < segments.size(); ++i) {
      const size_t k = (last + i) % segments.size();
      const auto &[p0, p1] = segments[k];
      if (std::min(p0.x, p1.x) - q.x > tolerance ||
          q.x - std::max(p0.x, p1.x) > tolerance ||
          std::min(p0.y, p1.y) - q.y > tolerance ||
          q.y - std::max(p0.y, p1.y) > tolerance) {
        continue;
      }
      if (distance(segments[k], q) <= tolerance) {
        last = k;
        return true;
      }
    }
    return false;
  }
};

bool is_filled(int winding, Fill fill) {
  switch (fill) {
    case Fill::NonZero:
      return winding != 0;
    case Fill::EvenOdd:
      return winding % 2 != 0;
    case Fill::Positive:
      return winding > 0;
    case Fill::Negative:
      return winding < 0;
  }
  return false;
}

bool combine(bool a, bool b, Op op) {
  switch (op) {
    case Op::Union:
      return a || b;
    case Op::Intersection:
      return a && b;
    case Op::Xor:
      return a != b;
    case Op::AMinusB:
      return a && !b;
    case Op::BMinusA:
      return b && !a;
  }
  return false;
}

/// Heights at which edges start, end or cross
std::vector<double> interesting_heights(std::span<const Edge> edges,
                                        double epsilon) {
  std::vector<double> ys;
  for (size_t i = 0; i < edges.size(); ++i) {
    const auto &e = edges[i];
    ys.push_back(e.p0.y);
    ys.push_back(e.p1.y);
    // Edges are sorted by p0.y
    for (size_t j = i + 1; j < edges.size() && edges[j].p0.y < e.p1.y; ++j) {
      const auto &f = edges[j];
      const double lo = f.p0.y;
      const double hi = std::min(e.p1.y, f.p1.y);
      const double d0 = e.x_at(lo) - f.x_at(lo);
      const double d1 = e.x_at(hi) - f.x_at(hi);
      if ((d0 < 0 && d1 > 0) || (d0 > 0 && d1 < 0)) {
        ys.push_back(std::lerp(lo, hi, d0 / (d0 - d1)));
      }
    }
  }
  std::ranges::sort(ys);
  std::vector<double> out;
  for (double y : ys) {
    if (out.empty() || y - out.back() > epsilon) {
      out.push_back(y);
    }
  }
  return out;
}

struct Sweep {
  double area = 0;                ///< Of the expected region
  std::vector<Segment> boundary;  ///< Of the expected region
  std::optional<Issue> wrong;     ///< Deepest wrong point
};

struct Prepared {
  std::vector<Segment> inputs;  ///< Those of a, then those of b
  size_t count_a;
  std::vector<Segment> result;
  double epsilon;  ///< For rounding errors only, unrelated to the tolerance
};

Prepared prepare(const Case &c, const Path &result) {
  Prepared out;
  const double max_error = c.tolerance / 50;
  out.inputs = flatten(c.a, max_error);
  out.count_a = out.inputs.size();
  const auto b = flatten(c.b, max_error);
  out.inputs.insert(out.inputs.end(), b.begin(), b.end());
  out.result = flatten(result, max_error);

  double extent = 0;
  for (const auto &s : out.inputs) {
    extent = std::max({extent, std::abs(s.p0.x), std::abs(s.p0.y)});
  }
  out.epsilon = extent * 1e-11;
  return out;
}

/// Finds the figure with the largest gap between its end and its start.
///
/// Such a gap would be closed when filling, but a figure that was meant to be
/// closed has none. So it is missing a part, even if the region is right.
std::optional<Issue> find_open_figure(const Path &path, double epsilon) {
  std::optional<Issue> worst;
  Pt start, cur;
  auto end_figure = [&] {
    const double gap = std::hypot(cur.x - start.x, cur.y - start.y);
    if (gap > epsilon && (!worst || gap > worst->distance)) {
      worst = Issue{Issue::Kind::Open, cur, gap};
    }
  };
  for (const auto &c : path) {
    if (c.type == 'M') {
      end_figure();
      start = c.p;
    }
    cur = c.type == 'Z' ? start : c.p;
  }
  end_figure();
  return worst;
}

/// Without `result_fill`, only the expected region is of interest
Sweep sweep(const Case &c,
            Op op,
            const Prepared &in,
            std::optional<Fill> result_fill) {
  std::vector<Edge> edges;
  auto add = [&edges](std::span<const Segment> segments, int path) {
    for (const auto &s : segments) {
      if (s.p0.y < s.p1.y) {
        edges.push_back({s.p0, s.p1, -1, path});
      } else if (s.p0.y > s.p1.y) {
        edges.push_back({s.p1, s.p0, 1, path});
      }
    }
  };
  add(std::span(in.inputs).first(in.count_a), 0);
  add(std::span(in.inputs).subspan(in.count_a), 1);
  add(in.result, 2);
  std::ranges::sort(edges, {}, [](const Edge &e) { return e.p0.y; });

  Sweep out;
  const auto ys = interesting_heights(edges, in.epsilon);

  // Alternating starts and ends of the expected region, at the current height
  std::vector<double> last_xs;
  // The boundary has a horizontal part wherever one side is in and the other
  // is not
  auto add_horizontals = [&](std::vector<double> xs, double y) {
    xs.insert(xs.end(), last_xs.begin(), last_xs.end());
    std::ranges::sort(xs);
    for (size_t i = 0; i + 1 < xs.size(); i += 2) {
      if (xs[i + 1] - xs[i] > in.epsilon) {
        out.boundary.push_back({{xs[i], y}, {xs[i + 1], y}});
      }
    }
  };

  Nearby near_input{in.inputs, c.tolerance};
  size_t next = 0;
  std::vector<const Edge *> active;
  std::vector<std::pair<double, const Edge *>> crossed;

  for (size_t i = 0; i + 1 < ys.size(); ++i) {
    const double lo = ys[i];
    const double hi = ys[i + 1];
    const double mid = (lo + hi) / 2;

    for (; next < edges.size() && edges[next].p0.y < mid; ++next) {
      active.push_back(&edges[next]);
    }
    std::erase_if(active, [mid](const Edge *e) { return e->p1.y <= mid; });

    crossed.clear();
    for (const auto *e : active) {
      crossed.emplace_back(e->x_at(mid), e);
    }
    std::ranges::sort(crossed, {}, [](const auto &x) { return x.first; });

    std::vector<double> xs_lo, xs_hi;
    std::array<int, 3> winding{};
    bool was_inside = false;

    for (size_t k = 0; k < crossed.size(); ++k) {
      const auto [x, edge] = crossed[k];
      winding[size_t(edge->path)] += edge->winding;
      const bool is_last = k + 1 == crossed.size();
      const double x_next = is_last ? x : crossed[k + 1].first;
      if (!is_last && x_next - x <= in.epsilon) {
        continue;  // Coincident edges act as one
      }

      const bool inside = combine(is_filled(winding[0], c.fill_a),
                                  is_filled(winding[1], c.fill_b), op);
      if (inside != was_inside) {
        const double x_lo = edge->x_at(lo);
        const double x_hi = edge->x_at(hi);
        out.boundary.push_back({{x_lo, lo}, {x_hi, hi}});
        xs_lo.push_back(x_lo);
        xs_hi.push_back(x_hi);
        was_inside = inside;
      }
      if (inside) {
        out.area += (x_next - x) * (hi - lo);
      }

      if (result_fill && inside != is_filled(winding[2], *result_fill)) {
        constexpr int kProbes = 8;
        for (int probe = 1; probe < kProbes; ++probe) {
          const Pt q{std::lerp(x, x_next, double(probe) / kProbes), mid};
          if (near_input.contains(q)) {
            continue;
          }
          const double d = distance(in.inputs, q);
          if (!out.wrong || d > out.wrong->distance) {
            out.wrong = Issue{Issue::Kind::Wrong, q, d, inside};
          }
        }
      }
    }

    add_horizontals(xs_lo, lo);
    last_xs = std::move(xs_hi);
  }
  if (!ys.empty()) {
    add_horizontals({}, ys.back());
  }
  return out;
}

}  // namespace

std::optional<Issue> verify(const Case &c,
                            Op op,
                            const Path &result,
                            Fill result_fill) {
  const auto prepared = prepare(c, result);
  const auto swept = sweep(c, op, prepared, result_fill);
  if (swept.wrong) {
    return swept.wrong;
  }
  if (const auto open = find_open_figure(result, prepared.epsilon)) {
    return open;
  }

  // Long edges are cut up, since their middle may stray while both ends are
  // fine
  std::optional<Issue> worst;
  Nearby near_boundary{swept.boundary, c.tolerance};
  for (const auto &s : prepared.result) {
    const double length = std::hypot(s.p1.x - s.p0.x, s.p1.y - s.p0.y);
    const int steps =
        int(std::clamp(std::ceil(length / (c.tolerance * 5)), 2.0, 100.0));
    for (int i = 0; i <= steps; ++i) {
      const double t = double(i) / steps;
      const Pt q{std::lerp(s.p0.x, s.p1.x, t), std::lerp(s.p0.y, s.p1.y, t)};
      if (near_boundary.contains(q)) {
        continue;
      }
      const double d = distance(swept.boundary, q);
      if (!worst || d > worst->distance) {
        worst = Issue{Issue::Kind::Messy, q, d, false};
      }
    }
  }
  return worst;
}

double expected_area(const Case &c, Op op) {
  return sweep(c, op, prepare(c, {}), std::nullopt).area;
}

double area_allowance(const Case &c) {
  double length = 0;
  for (const auto &s : prepare(c, {}).inputs) {
    length += std::hypot(s.p1.x - s.p0.x, s.p1.y - s.p0.y);
  }
  // Leaves room for circles, which cubics can only approximate
  return length * c.tolerance / 5;
}

}  // namespace boolcases
