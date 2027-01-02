// Copyright (C) 2026 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

/// Times boolean operations, in total and per step. See `kUsage`.

#include "fl_boolean_op_priv.h"
#include "fl_path_graph_cookie_util.h"
#include "fl_path_graph_slivers.h"

#include "test_path.h"

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <format>
#include <fstream>
#include <iostream>
#include <map>
#include <numbers>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#if defined(__GLIBC__)
#include <malloc.h>
#endif

#if defined(__linux__)
#include <linux/perf_event.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif

using namespace flbool;
using namespace flbool::test;

namespace {

constexpr std::string_view kUsage =
    R"(Usage: flbool_bench [options] [filter...]

Only runs benchmarks with one of the filters in their name, or all without any.

  --save FILE     Write the results to FILE
  --compare FILE  Show the difference with results that were saved before, and
                  whether the paths that come out are still the same
  --time          Measure time, even if CPU cycles can be counted
  --once          Run everything once, to check that it works
  --help          Show this

Counts the CPU cycles of the program if the system allows it (only on Linux), as
they do not depend on the clock speed. Otherwise it measures time, which can be
very different from one run to the next.

Only compare results of the same machine and build options.
)";

// == Shapes ==

enum struct Kind { Polygon, Quads, Cubics };

/// Closed outline around a center, with `count` curves of `kind`. It goes in
/// and out by about half the length of a curve, so the number of crossings with
/// another one does not depend much on `count`.
TestPath wavy_circle(Kind kind,
                     int count,
                     double cx,
                     double cy,
                     double radius = 300) {
  const double step = 2 * std::numbers::pi / count;
  const double wave = 0.5 * step * radius;

  auto at = [&](double index, double offset) {
    const double r = radius + offset;
    return Pt{cx + r * std::cos(index * step), cy + r * std::sin(index * step)};
  };

  TestPath path;
  const auto start = at(0, 0);
  path.move_to(start.x, start.y);
  for (int i = 0; i < count; ++i) {
    const double side = i % 2 == 0 ? wave : -wave;
    // Exactly the same point, for a closed figure
    const auto to = i + 1 < count ? at(i + 1, 0) : start;
    switch (kind) {
      case Kind::Polygon: {
        const auto peak = at(i + 0.5, side);
        path.line_to(peak.x, peak.y);
        if (i + 1 < count) {
          path.line_to(to.x, to.y);
        }
        break;
      }
      case Kind::Quads: {
        const auto c = at(i + 0.5, side);
        path.quad_to(c.x, c.y, to.x, to.y);
        break;
      }
      case Kind::Cubics: {
        const auto c0 = at(i + 1.0 / 3, side);
        const auto c1 = at(i + 2.0 / 3, -side);
        path.cubic_to(c0.x, c0.y, c1.x, c1.y, to.x, to.y);
        break;
      }
    }
  }
  path.close();
  return path;
}

void append(TestPath &path, const TestPath &other) {
  path.cmds.insert(path.cmds.end(), other.cmds.begin(), other.cmds.end());
}

/// Vertical teeth on a horizontal bar, or the other way around
TestPath comb(int teeth, bool isVertical) {
  const double length = teeth * 10;
  std::vector<Pt> pts{{-10, -10}, {length, -10}};
  for (int i = teeth - 1; i >= 0; --i) {
    const double x = i * 10;
    pts.push_back({x + 5, i == teeth - 1 ? -10.0 : 0.0});
    pts.push_back({x + 5, length});
    pts.push_back({x, length});
    pts.push_back({x, 0});
  }
  pts.push_back({-10, 0});
  // The last tooth ends at the bar, so skip the corner to its right
  pts.erase(pts.begin() + 1);
  if (!isVertical) {
    for (auto &p : pts) {
      std::swap(p.x, p.y);
    }
  }
  return polygon(pts);
}

TestPath circle_grid(int perSide) {
  TestPath path;
  for (int y = 0; y < perSide; ++y) {
    for (int x = 0; x < perSide; ++x) {
      append(path, circle(x * 20, y * 20, 7));
    }
  }
  return path;
}

/// Writes outlines like those of a TrueType font: lines and quads, holes in the
/// other direction, and strokes of a letter that overlap
struct Glyphs {
  void rect(double x0, double y0, double x1, double y1) {
    append(path,
           polygon({{x + x0, y0}, {x + x1, y0}, {x + x1, y1}, {x + x0, y1}}));
  }

  void ellipse(double cx, double cy, double rx, double ry, bool isHole) {
    constexpr int kCount = 8;
    const double step = (isHole ? -2 : 2) * std::numbers::pi / kCount;
    const double k = 1 / std::cos(step / 2);
    path.move_to(x + cx + rx, cy);
    for (int i = 0; i < kCount; ++i) {
      const double mid = (i + 0.5) * step;
      const double to = (i + 1) % kCount * step;
      path.quad_to(x + cx + rx * k * std::cos(mid), cy + ry * k * std::sin(mid),
                   x + cx + rx * std::cos(to), cy + ry * std::sin(to));
    }
    path.close();
  }

  void bowl(double y0, double y1, double right, double inset, bool isHole) {
    const double l = x + 10 + inset;
    const double r = x + right - inset;
    const double t = y0 + inset;
    const double b = y1 - inset;
    const double m = (t + b) / 2;
    const double mid = x + right / 2;
    if (isHole) {
      path.move_to(l, t);
      path.line_to(l, b);
      path.line_to(mid, b);
      path.quad_to(r, b, r, m);
      path.quad_to(r, t, mid, t);
    } else {
      path.move_to(l, t);
      path.line_to(mid, t);
      path.quad_to(r, t, r, m);
      path.quad_to(r, b, mid, b);
      path.line_to(l, b);
    }
    path.close();
  }

  void add(char c) {
    switch (c) {
      case 'B':
        bowl(0, 52, 52, 0, false);
        bowl(0, 52, 52, 10, true);
        bowl(46, 100, 58, 0, false);
        bowl(46, 100, 58, 10, true);
        rect(5, 0, 20, 100);
        x += 65;
        break;
      case 'o':
        ellipse(32, 65, 28, 36, false);
        ellipse(32, 65, 16, 25, true);
        x += 65;
        break;
      case 'd':
        ellipse(32, 65, 28, 36, false);
        ellipse(32, 65, 16, 25, true);
        rect(47, 0, 60, 100);
        x += 70;
        break;
      case 'l':
        rect(5, 0, 18, 100);
        x += 24;
        break;
      case 'x':
        append(
            path,
            polygon({{x + 2, 30}, {x + 17, 30}, {x + 58, 100}, {x + 43, 100}}));
        append(
            path,
            polygon({{x + 43, 30}, {x + 58, 30}, {x + 17, 100}, {x + 2, 100}}));
        x += 60;
        break;
      default:
        x += 30;
    }
  }

  static TestPath text(std::string_view str, double offset = 0) {
    Glyphs glyphs;
    glyphs.x = offset;
    for (const char c : str) {
      glyphs.add(c);
    }
    return std::move(glyphs.path);
  }

  TestPath path;
  double x = 0;
};

// == Cases ==

struct Case {
  std::string name;
  std::vector<TestPath> paths;
  BooleanOperator op = BooleanOperator::Union;
};

std::vector<Case> all_cases() {
  std::vector<Case> cases;

  // Base

  constexpr int kFew = 8;
  constexpr int kMany = 1000;

  const std::pair<Kind, std::string_view> kinds[] = {
      {Kind::Polygon, "polygon"},
      {Kind::Quads, "quads"},
      {Kind::Cubics, "cubics"},
  };
  for (const auto &[kind, name] : kinds) {
    for (const int count : {kFew, kMany}) {
      const auto a = wavy_circle(kind, count, 0, 0);
      const auto prefix =
          std::format("base/{}/{}", name, count == kFew ? "few" : "many");
      cases.push_back(
          {prefix + "/apart", {a, wavy_circle(kind, count, 1000, 0)}});
      cases.push_back(
          {prefix + "/overlap", {a, wavy_circle(kind, count, 200, 150)}});
    }
  }

  // Operators, union is in the base ones

  const std::pair<BooleanOperator, std::string_view> operators[] = {
      {BooleanOperator::Intersection, "intersection"},
      {BooleanOperator::Exclusion, "exclusion"},
      {BooleanOperator::AWithoutB, "a_without_b"},
      {BooleanOperator::BWithoutA, "b_without_a"},
  };
  for (const auto &[op, name] : operators) {
    cases.push_back({std::format("operator/{}", name),
                     {wavy_circle(Kind::Cubics, kMany, 0, 0),
                      wavy_circle(Kind::Cubics, kMany, 200, 150)},
                     op});
  }

  // Number of paths

  for (const int count : {3, 10, 30}) {
    std::vector<TestPath> paths;
    for (int i = 0; i < count; ++i) {
      paths.push_back(circle(i * 100, i * 50, 300));
    }
    cases.push_back({std::format("paths/{}", count), std::move(paths)});
  }

  // Circles. The tolerances stay the same, so large ones are more precise.

  for (const int radius : {1, 10, 100, 1000, 10000}) {
    const double r = radius;
    cases.push_back({std::format("circles/radius_{}", radius),
                     {circle(0, 0, r), circle(r, r, r)}});
  }
  // The ones above cross exactly where their curves meet. Most do not.
  cases.push_back(
      {"circles/shifted", {circle(0, 0, 100), circle(50, 20, 100)}});
  cases.push_back(
      {"circles/shifted_little", {circle(0, 0, 100), circle(10, 3, 100)}});
  cases.push_back({"circles/equal", {circle(0, 0, 300), circle(0, 0, 300)}});

  cases.push_back({"circles/equal_reversed",
                   {circle(0, 0, 300), reversed(circle(0, 0, 300))}});

  // The same with conics. Rotated ones are still equal, those above are not.
  for (const int degrees : {0, 1, 30, 45}) {
    const double angle = degrees * std::numbers::pi / 180;
    cases.push_back({std::format("conics/rotated_{}", degrees),
                     {conicCircle(0, 0, 300), conicCircle(0, 0, 300, angle)}});
  }
  cases.push_back(
      {"conics/shifted", {conicCircle(0, 0, 100), conicCircle(50, 20, 100)}});
  cases.push_back({"conics/shifted_little",
                   {conicCircle(0, 0, 100), conicCircle(10, 3, 100)}});

  // The bounds of long diagonal lines cover many curves that they are not close
  // to
  cases.push_back(
      {"circles/cut_diagonally",
       {circle_grid(5),
        polygon({{-200, -210}, {300, 290}, {300, 300}, {-200, -200}})},
       BooleanOperator::AWithoutB});

  // Curves that are a part of another one, or have a part of it in common
  const auto wavy = wavy_circle(Kind::Cubics, 100, 0, 0);
  cases.push_back({"shared/divided", {wavy, divided(wavy, 0.37)}});
  auto cutOut = [&wavy](size_t first, size_t last) {
    TestPath path;
    for (size_t i = first; i <= last; ++i) {
      const auto [from, part] =
          partOf(wavy.cmds[i - 1].p, wavy.cmds[i], i == first ? 0.3 : 0,
                 i == last ? 0.7 : 1);
      if (i == first) {
        path.move_to(from.x, from.y);
      }
      path.cmds.push_back(part);
    }
    path.line_to(0, 0);
    path.close();
    return path;
  };
  cases.push_back({"shared/part", {cutOut(5, 60), cutOut(40, 95)}});
  cases.push_back({"shared/part_reversed", {wavy, reversed(cutOut(5, 60))}});

  // Interesting ones

  constexpr std::string_view kText = "Bold ox Bold ox Bold ox Bold ox";
  cases.push_back(
      {"glyphs/union_shifted", {Glyphs::text(kText), Glyphs::text(kText, 3)}});
  cases.push_back({"glyphs/cut_by_band",
                   {Glyphs::text(kText), rect(-10, 45, 3000, 20)},
                   BooleanOperator::AWithoutB});

  cases.push_back({"comb/50",
                   {comb(50, true), comb(50, false)},
                   BooleanOperator::Exclusion});

  // More shapes also means more of them at the same place of the sweep
  for (const int perSide : {10, 50}) {
    const double size = perSide * 20 + 20;
    cases.push_back({std::format("small_in_large/{}", perSide * perSide),
                     {rect(-20, -20, size, size), circle_grid(perSide)},
                     BooleanOperator::AWithoutB});
  }

  // All bars cross the sweep line at the same time
  for (const int count : {1000, 4000}) {
    TestPath bars;
    for (int i = 0; i < count; ++i) {
      append(bars, rect(i % 7, i * 4, 1000, 2));
    }
    cases.push_back({std::format("active/{}", count),
                     {bars, rect(500, -10, 20, count * 4 + 20)}});
  }

  // About the size of the grid, so outlines cross many times. Leaves slivers.
  cases.push_back(
      {"almost_equal/circles", {circle(0, 0, 300), circle(0.01, 0, 300)}});
  cases.push_back({"almost_equal/cubics",
                   {wavy_circle(Kind::Cubics, 100, 0, 0),
                    wavy_circle(Kind::Cubics, 100, 0.01, 0.01)}});

  return cases;
}

// == Timing ==

using Clock = std::chrono::steady_clock;

/// Counts the CPU cycles of this program, or nanoseconds if that is not
/// possible
class Counter {
 public:
  Counter() = default;
  Counter(const Counter &) = delete;
  Counter &operator=(const Counter &) = delete;

  ~Counter() {
#if defined(__linux__)
    if (m_file >= 0) {
      close(m_file);
    }
#endif
  }

  /// Keeps measuring time if the system does not allow it
  void try_count_cycles() {
#if defined(__linux__)
    perf_event_attr attr{};
    attr.type = PERF_TYPE_HARDWARE;
    attr.size = sizeof(attr);
    attr.config = PERF_COUNT_HW_CPU_CYCLES;
    // Counting the kernel as well usually needs more permissions
    attr.exclude_kernel = 1;
    attr.exclude_hv = 1;
    m_file = int(syscall(SYS_perf_event_open, &attr, 0, -1, -1, 0));
    if (m_file >= 0 && read_cycles() == 0) {
      // Some virtual machines have the counter, but it never counts
      close(m_file);
      m_file = -1;
    }
#endif
  }

  [[nodiscard]] bool is_cycles() const { return m_file >= 0; }

  [[nodiscard]] double now() const {
    return is_cycles() ? double(read_cycles())
                       : std::chrono::duration<double, std::nano>(
                             Clock::now().time_since_epoch())
                             .count();
  }

 private:
  [[nodiscard]] uint64_t read_cycles() const {
    uint64_t cycles = 0;
#if defined(__linux__)
    if (read(m_file, &cycles, sizeof(cycles)) != sizeof(cycles)) {
      return 0;
    }
#endif
    return cycles;
  }

  int m_file = -1;
};

Counter counter;

constexpr std::array<std::string_view, 8> kSteps = {
    "read",  "split",   "intersect", "queue",
    "sweep", "slivers", "stitch",    "write"};

/// In the unit of `counter`
struct Times {
  double total = 0;
  std::array<double, kSteps.size()> steps{};
};

/// The same as the public `boolean_op`, but adds the time of each step to
/// `times`. `run_case` checks that the results are equal.
void timed_boolean_op(const std::vector<const IPathSource *> &paths,
                      const BooleanOptions &opts,
                      IPathSink &sink,
                      Times &times) {
  auto last = counter.now();
  size_t step = 0;
  auto finish = [&](size_t index) {
    const auto now = counter.now();
    times.steps[index] += now - last;
    last = now;
  };

  auto current = RawGraph::build_from_source(*paths.front());
  for (size_t i = 1; i < paths.size(); ++i) {
    const auto next = RawGraph::build_from_source(*paths[i]);
    finish(step = 0);

    auto store = create_edge_store(current, next, opts);
    finish(++step);

    StableSnapRound::run_partial(store, opts);
    finish(++step);

    const auto queue = StableSnapRound::create_sweep_event_queue(
        store, 1.0 / opts.m_snap_round_tolerance);
    finish(++step);

    auto graph = sweep(queue, opts);
    finish(++step);

    graph = remove_slivers(std::move(graph), current, next, opts);
    finish(++step);

    current = PathGraphCookieUtil::replaceCookies(graph, store, opts.m_stitch,
                                                  opts.m_snap_round_tolerance);
    finish(++step);
  }
  PathGraph(std::move(current)).write_to_sink(sink);
  finish(kSteps.size() - 1);
}

bool is_equal(const TestPath &a, const TestPath &b) {
  auto isSame = [](Pt p, Pt q) { return p.x == q.x && p.y == q.y; };
  return std::ranges::equal(
      a.cmds, b.cmds, [&](const TestPath::Cmd &x, const TestPath::Cmd &y) {
        return x.type == y.type && isSame(x.c0, y.c0) && isSame(x.c1, y.c1) &&
               isSame(x.p, y.p) && x.w == y.w;
      });
}

/// Differs if any bit of a path does, except by accident
uint64_t hash_of(const TestPath &path) {
  uint64_t hash = 0xcbf29ce484222325;  // FNV-1a, but for 64 bits at a time
  auto add = [&hash](uint64_t value) {
    hash = (hash ^ value) * 0x100000001b3;
    hash ^= hash >> 32;
  };
  for (const auto &cmd : path.cmds) {
    add(uint64_t(cmd.type));
    for (const Pt &pt : {cmd.c0, cmd.c1, cmd.p}) {
      add(std::bit_cast<uint64_t>(pt.x));
      add(std::bit_cast<uint64_t>(pt.y));
    }
    if (cmd.type == 'W') {
      add(std::bit_cast<uint64_t>(cmd.w));
    }
  }
  return hash;
}

double median(std::vector<double> values) {
  const auto mid = values.begin() + std::ptrdiff_t(values.size() / 2);
  std::nth_element(values.begin(), mid, values.end());
  return *mid;
}

struct Result {
  /// Medians
  Times times;
  /// Median deviation from the median total, relative to it
  double spread = 0;
  /// Of the path that comes out
  uint64_t hash = 0;
};

/// Returns false if the operation fails
bool run_case(const Case &benchCase, bool isOnce, Result &result) {
  std::vector<const IPathSource *> paths;
  for (const auto &path : benchCase.paths) {
    paths.push_back(&path);
  }
  BooleanOptions opts;
  opts.m_operator = benchCase.op;

  // Also warms up
  Times unused;
  TestPath expected, actual;
  if (boolean_op(paths, opts, &expected) != BooleanStatus::Ok) {
    std::cerr << benchCase.name << ": operation failed\n";
    return false;
  }
  timed_boolean_op(paths, opts, actual, unused);
  if (expected.cmds.empty()) {
    std::cerr << benchCase.name << ": the result is empty\n";
    return false;
  }
  if (!is_equal(expected, actual)) {
    std::cerr << benchCase.name
              << ": steps have another result than boolean_op\n";
    return false;
  }

  result.hash = hash_of(expected);

  constexpr auto kDuration = std::chrono::milliseconds(300);
  constexpr size_t kMinSamples = 11;
  std::vector<double> totals;
  std::array<std::vector<double>, kSteps.size()> steps;

  const auto start = Clock::now();
  do {
    TestPath out;
    const auto from = counter.now();
    boolean_op(paths, opts, &out);
    totals.push_back(counter.now() - from);

    Times times;
    TestPath stepsOut;
    timed_boolean_op(paths, opts, stepsOut, times);
    for (size_t i = 0; i < kSteps.size(); ++i) {
      steps[i].push_back(times.steps[i]);
    }
  } while (!isOnce &&
           (totals.size() < kMinSamples || Clock::now() - start < kDuration));

  result.times.total = median(totals);
  for (size_t i = 0; i < kSteps.size(); ++i) {
    result.times.steps[i] = median(std::move(steps[i]));
  }
  for (auto &total : totals) {
    total = std::abs(total - result.times.total);
  }
  result.spread = median(std::move(totals)) / result.times.total;
  return true;
}

// == Output ==

using Results = std::map<std::string, Result>;

/// First line of a file, so that others are not read by accident. Neither are
/// those with another unit.
std::string header() {
  const std::string_view unit = counter.is_cycles() ? "cycles" : "ns";
  std::string line =
      std::format("flbool_bench_2\thash\tspread\ttotal_{}", unit);
  for (const auto step : kSteps) {
    line += std::format("\t{}_{}", step, unit);
  }
  return line;
}

bool save(const std::string &fileName, const Results &results) {
  std::ofstream file(fileName);
  file << header() << '\n';
  for (const auto &[name, result] : results) {
    file << name << '\t' << result.hash << '\t' << result.spread << '\t'
         << std::format("{:.0f}", result.times.total);
    for (const double step : result.times.steps) {
      file << std::format("\t{:.0f}", step);
    }
    file << '\n';
  }
  file.close();
  return bool(file);
}

bool load(const std::string &fileName, Results &results) {
  std::ifstream file(fileName);
  std::string line;
  if (!std::getline(file, line) || line != header()) {
    return false;
  }
  while (std::getline(file, line)) {
    std::istringstream fields(line);
    std::string name;
    Result result;
    fields >> name >> result.hash >> result.spread >> result.times.total;
    for (auto &step : result.times.steps) {
      fields >> step;
    }
    if (!fields || !(result.times.total > 0)) {
      return false;
    }
    results[name] = result;
  }
  return true;
}

std::string format_time(double time) {
  const bool isCycles = counter.is_cycles();
  if (time < 1e6) {
    return std::format("{:.1f} {}", time / 1e3, isCycles ? "kc" : "us");
  }
  return std::format("{:.2f} {}", time / 1e6, isCycles ? "Mc" : "ms");
}

void print_header(bool isComparing) {
  std::cout << std::format("{:<28}{:>11}{:>8}", "", "total", "spread");
  if (isComparing) {
    std::cout << std::format("{:>11}{:>9}  ", "before", "change");
  }
  for (const auto step : kSteps) {
    std::cout << std::format("{:>10}", step);
  }
  std::cout << '\n';
}

void print(const std::string &name, const Result &result) {
  std::cout << std::format("{:<28}{:>11}{:>7.1f}%", name,
                           format_time(result.times.total),
                           result.spread * 100);
}

/// Steps as part of the total
void print_steps(const Result &result) {
  for (const double step : result.times.steps) {
    std::cout << std::format("{:>9.1f}%", 100 * step / result.times.total);
  }
}

/// How much each step changed, as part of the total before. So these add up to
/// about the total change.
void print_change(const Result &before, const Result &after) {
  const double change = after.times.total / before.times.total - 1;
  // An estimate. Runs can differ more than the samples of a single one.
  const bool isNoise =
      std::abs(change) < std::max(0.03, 3 * (before.spread + after.spread));
  std::cout << std::format("{:>11}{:>+8.1f}%{}",
                           format_time(before.times.total), 100 * change,
                           isNoise ? "  " : " *");
  for (size_t i = 0; i < kSteps.size(); ++i) {
    std::cout << std::format(
        "{:>+9.1f}%", 100 * (after.times.steps[i] - before.times.steps[i]) /
                          before.times.total);
  }
  if (after.hash != before.hash) {
    std::cout << "  other result";
  }
}

}  // namespace

int main(int argc, char **argv) {
#if defined(__GLIBC__)
  // Otherwise memory may go back to the system after each call, and getting it
  // again takes a part of the time that depends on the size of the case
  mallopt(M_MMAP_THRESHOLD, 1 << 30);
  mallopt(M_TRIM_THRESHOLD, 1 << 30);
#endif

  std::string saveFile, compareFile;
  std::vector<std::string_view> filters;
  bool isOnce = false;
  bool isTime = false;

  for (int i = 1; i < argc; ++i) {
    const std::string_view arg = argv[i];
    if (arg == "--help") {
      std::cout << kUsage;
      return 0;
    }
    if (arg == "--once") {
      isOnce = true;
    } else if (arg == "--time") {
      isTime = true;
    } else if ((arg == "--save" || arg == "--compare") && i + 1 < argc) {
      (arg == "--save" ? saveFile : compareFile) = argv[++i];
    } else if (arg.starts_with("-")) {
      std::cerr << kUsage;
      return 2;
    } else {
      filters.push_back(arg);
    }
  }

  if (!isTime) {
    counter.try_count_cycles();
    if (!counter.is_cycles()) {
      std::cerr << "Cannot count CPU cycles, measuring time instead\n";
    }
  }

  Results before;
  if (!compareFile.empty() && !load(compareFile, before)) {
    std::cerr << "Cannot read results from " << compareFile
              << ", or they are in another unit\n";
    return 2;
  }

#if !defined(NDEBUG)
  std::cerr << "Warning: this is a debug build\n";
#endif

  Results results;
  bool isOk = true;
  print_header(!compareFile.empty());

  for (const auto &benchCase : all_cases()) {
    const auto &name = benchCase.name;
    if (!filters.empty() &&
        std::ranges::none_of(filters, [&name](std::string_view filter) {
          return name.find(filter) != std::string::npos;
        })) {
      continue;
    }

    Result result;
    if (!run_case(benchCase, isOnce, result)) {
      isOk = false;
      continue;
    }
    print(name, result);
    if (const auto it = before.find(name); it != before.end()) {
      print_change(it->second, result);
    } else if (compareFile.empty()) {
      print_steps(result);
    } else {
      std::cout << "        new";
    }
    std::cout << std::endl;
    results[name] = result;
  }

  if (results.empty() && isOk) {
    std::cerr << "No benchmark matches\n";
    return 2;
  }
  if (!saveFile.empty() && !save(saveFile, results)) {
    std::cerr << "Cannot write results to " << saveFile << '\n';
    return 2;
  }
  return isOk ? 0 : 1;
}
