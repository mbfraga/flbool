// Copyright (C) 2026 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#include "../include/flbool/flbool.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <limits>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "../include/flbool/fl_boolean_op.h"
#include "../include/flbool/fl_queries.h"

using namespace flbool;

static_assert(FLBOOL_OK == int(BooleanStatus::Ok));
static_assert(FLBOOL_NO_RESULT == int(BooleanStatus::NoResult));
static_assert(FLBOOL_INVALID_TOLERANCE == int(BooleanStatus::InvalidTolerance));
static_assert(FLBOOL_INVALID_COORDINATE ==
              int(BooleanStatus::InvalidCoordinate));

static_assert(FLBOOL_UNION == int(BooleanOperator::Union));
static_assert(FLBOOL_INTERSECTION == int(BooleanOperator::Intersection));
static_assert(FLBOOL_EXCLUSION == int(BooleanOperator::Exclusion));
static_assert(FLBOOL_A_WITHOUT_B == int(BooleanOperator::AWithoutB));
static_assert(FLBOOL_B_WITHOUT_A == int(BooleanOperator::BWithoutA));

static_assert(FLBOOL_NON_ZERO == int(WindingOperator::NonZero));
static_assert(FLBOOL_EVEN_ODD == int(WindingOperator::EvenOdd));
static_assert(FLBOOL_POSITIVE == int(WindingOperator::Positive));
static_assert(FLBOOL_NEGATIVE == int(WindingOperator::Negative));

static_assert(FLBOOL_INSIDE == int(ClipSide::Inside));
static_assert(FLBOOL_OUTSIDE == int(ClipSide::Outside));

/// Writes a result into arrays
struct flbool_result final : IPathSink {
  void move_to(double x, double y) override { add(FLBOOL_MOVE_TO, {x, y}); }
  void line_to(double x, double y) override { add(FLBOOL_LINE_TO, {x, y}); }
  void quad_to(double c0x, double c0y, double x, double y) override {
    add(FLBOOL_QUAD_TO, {c0x, c0y, x, y});
  }
  void cubic_to(double c0x,
                double c0y,
                double c1x,
                double c1y,
                double x,
                double y) override {
    add(FLBOOL_CUBIC_TO, {c0x, c0y, c1x, c1y, x, y});
  }
  void conic_to(double c0x,
                double c0y,
                double x,
                double y,
                double weight) override {
    add(FLBOOL_CONIC_TO, {c0x, c0y, x, y});
    m_weights.push_back(weight);
  }
  void close() override { add(FLBOOL_CLOSE, {}); }

  void source(const SegmentSource &source) override {
    m_next_source = {source.m_path, source.m_command, source.m_t0, source.m_t1};
  }

  void add(int cmd, std::initializer_list<double> coords) {
    m_cmds.push_back(uint8_t(cmd));
    m_coords.insert(m_coords.end(), coords);
    m_sources.push_back(std::exchange(m_next_source, kNoSource));
  }

  static constexpr flbool_source kNoSource{-1, -1, 0, 0};

  std::vector<uint8_t> m_cmds;
  std::vector<double> m_coords;
  std::vector<double> m_weights;         ///< Of every conic
  std::vector<flbool_source> m_sources;  ///< Of every command
  flbool_source m_next_source = kNoSource;
};

namespace {

/// By command
constexpr size_t kCoordCounts[] = {2, 2, 4, 6, 0, 4};

/// Reads a path from arrays, which have to be valid
struct ArraySource : IPathSource {
  explicit ArraySource(const flbool_path &path) : m_path(path) {}

  void stream_to(IPathSink &sink) const override {
    const double *c = m_path.coords;
    const double *weight = m_path.weights;
    for (size_t i = 0; i < m_path.cmd_count; ++i) {
      switch (m_path.cmds[i]) {
        case FLBOOL_MOVE_TO:
          sink.move_to(c[0], c[1]);
          break;
        case FLBOOL_LINE_TO:
          sink.line_to(c[0], c[1]);
          break;
        case FLBOOL_QUAD_TO:
          sink.quad_to(c[0], c[1], c[2], c[3]);
          break;
        case FLBOOL_CUBIC_TO:
          sink.cubic_to(c[0], c[1], c[2], c[3], c[4], c[5]);
          break;
        case FLBOOL_CONIC_TO:
          sink.conic_to(c[0], c[1], c[2], c[3], *weight++);
          break;
        default:
          sink.close();
      }
      c += kCoordCounts[m_path.cmds[i]];
    }
  }

  flbool_path m_path;
};

bool is_valid_path(const flbool_path &path) {
  if ((path.cmd_count > 0 && !path.cmds) ||
      (path.coord_count > 0 && !path.coords) ||
      (path.weight_count > 0 && !path.weights)) {
    return false;
  }
  size_t coordCount = 0;
  size_t weightCount = 0;
  for (size_t i = 0; i < path.cmd_count; ++i) {
    if (path.cmds[i] > FLBOOL_CONIC_TO) {
      return false;
    }
    coordCount += kCoordCounts[path.cmds[i]];
    weightCount += path.cmds[i] == FLBOOL_CONIC_TO;
  }
  return coordCount == path.coord_count && weightCount == path.weight_count;
}

bool are_valid_paths(const flbool_path *paths, size_t count) {
  return count == 0 ||
         (paths && std::all_of(paths, paths + count, is_valid_path));
}

bool is_within(int32_t value, int32_t last) {
  return value >= 0 && value <= last;
}

BooleanOptions convert(const flbool_options &opts) {
  BooleanOptions result;
  result.m_operator = BooleanOperator(opts.op);
  result.m_winding_opA = WindingOperator(opts.winding_a);
  result.m_winding_opB = WindingOperator(opts.winding_b);
  result.m_stitch = opts.stitch != 0;
  result.m_remove_slivers = opts.remove_slivers != 0;
  result.m_flatten_tolerance = opts.flatten_tolerance;
  result.m_simplify_tolerance = opts.simplify_tolerance;
  result.m_snap_round_tolerance = opts.snap_round_tolerance;
  result.m_split_quad_tolerance = opts.split_quad_tolerance;
  return result;
}

/// Null if they are not valid. `opts` can be null for the defaults.
std::optional<BooleanOptions> read_options(const flbool_options *opts) {
  // Options that the caller does not know about keep their defaults
  flbool_options options;
  flbool_options_init(&options, sizeof(options));
  if (opts) {
    if (opts->size < sizeof(opts->size)) {
      return {};
    }
    std::memcpy(&options, opts, std::min(opts->size, sizeof(options)));
  }
  if (!is_within(options.op, FLBOOL_B_WITHOUT_A) ||
      !is_within(options.winding_a, FLBOOL_NEGATIVE) ||
      !is_within(options.winding_b, FLBOOL_NEGATIVE)) {
    return {};
  }
  return convert(options);
}

/// Several paths, as the C++ API takes them
struct ArraySources {
  ArraySources(const flbool_path *paths, size_t count)
      : m_sources(paths, paths + count) {
    m_pointers.reserve(count);
    for (const auto &source : m_sources) {
      m_pointers.push_back(&source);
    }
  }
  ArraySources(const ArraySources &) = delete;
  ArraySources &operator=(const ArraySources &) = delete;

  std::vector<ArraySource> m_sources;
  std::vector<const IPathSource *> m_pointers;
};

/// Calls a function that returns a status. Exceptions must not get into C code.
/// Only allocations throw.
template <typename Function>
flbool_status without_exceptions(Function function) {
  try {
    return flbool_status(function());
  } catch (...) {
    return FLBOOL_OUT_OF_MEMORY;
  }
}

/// Calls a function that writes to a sink, and returns a status
template <typename Function>
flbool_status write_result(flbool_result **result, Function function) {
  return without_exceptions([&] {
    auto output = std::make_unique<flbool_result>();
    const BooleanStatus status = function(output.get());
    if (status == BooleanStatus::Ok) {
      *result = output.release();
    }
    return status;
  });
}

/// Sets `result` to what a function returns for a path
template <typename Result, typename Function>
flbool_status query(const flbool_path *path,
                    Result *result,
                    Function function) {
  if (!result) {
    return FLBOOL_NO_RESULT;
  }
  if (!are_valid_paths(path, 1)) {
    return FLBOOL_INVALID_PATH;
  }
  return without_exceptions([&] {
    *result = function(ArraySource(*path));
    return FLBOOL_OK;
  });
}

}  // namespace

void flbool_options_init(flbool_options *opts, size_t size) {
  const BooleanOptions defaults;
  const flbool_options result{
      .size = size,
      .op = int32_t(defaults.m_operator),
      .winding_a = int32_t(defaults.m_winding_opA),
      .winding_b = int32_t(defaults.m_winding_opB),
      .stitch = defaults.m_stitch,
      .remove_slivers = defaults.m_remove_slivers,
      .flatten_tolerance = defaults.m_flatten_tolerance,
      .simplify_tolerance = defaults.m_simplify_tolerance,
      .snap_round_tolerance = defaults.m_snap_round_tolerance,
      .split_quad_tolerance = defaults.m_split_quad_tolerance,
  };
  std::memcpy(opts, &result, std::min(size, sizeof(result)));
}

flbool_status flbool_boolean_op(const flbool_path *paths,
                                size_t path_count,
                                const flbool_options *opts,
                                flbool_result **result) {
  if (!result) {
    return FLBOOL_NO_RESULT;
  }
  *result = nullptr;

  const auto options = read_options(opts);
  if (!options) {
    return FLBOOL_INVALID_OPTIONS;
  }
  if (!are_valid_paths(paths, path_count)) {
    return FLBOOL_INVALID_PATH;
  }
  return write_result(result, [&](IPathSink *sink) {
    return boolean_op(ArraySources(paths, path_count).m_pointers, *options,
                      sink);
  });
}

flbool_status flbool_clip_lines(const flbool_path *lines,
                                const flbool_path *area,
                                int32_t side,
                                const flbool_options *opts,
                                flbool_result **result) {
  if (!result) {
    return FLBOOL_NO_RESULT;
  }
  *result = nullptr;

  const auto options = read_options(opts);
  if (!options || !is_within(side, FLBOOL_OUTSIDE)) {
    return FLBOOL_INVALID_OPTIONS;
  }
  if (!are_valid_paths(lines, 1) || !are_valid_paths(area, 1)) {
    return FLBOOL_INVALID_PATH;
  }
  return write_result(result, [&](IPathSink *sink) {
    return clip_lines(ArraySource(*lines), ArraySource(*area), ClipSide(side),
                      *options, sink);
  });
}

flbool_path flbool_result_path(const flbool_result *result) {
  return {result->m_cmds.data(),    result->m_cmds.size(),
          result->m_coords.data(),  result->m_coords.size(),
          result->m_weights.data(), result->m_weights.size()};
}

const flbool_source *flbool_result_sources(const flbool_result *result) {
  return result->m_sources.data();
}

void flbool_result_free(flbool_result *result) {
  delete result;
}

flbool_status flbool_has_area(const flbool_path *paths,
                              size_t path_count,
                              const flbool_options *opts,
                              int32_t *result) {
  if (!result) {
    return FLBOOL_NO_RESULT;
  }
  const auto options = read_options(opts);
  if (!options) {
    return FLBOOL_INVALID_OPTIONS;
  }
  if (!are_valid_paths(paths, path_count)) {
    return FLBOOL_INVALID_PATH;
  }
  return without_exceptions([&] {
    bool hasArea = false;
    const auto status = has_area(ArraySources(paths, path_count).m_pointers,
                                 *options, &hasArea);
    if (status == BooleanStatus::Ok) {
      *result = hasArea;
    }
    return status;
  });
}

flbool_status flbool_signed_area(const flbool_path *path, double *result) {
  return query(path, result, signed_area);
}

flbool_status flbool_bounds(const flbool_path *path, flbool_rect *result) {
  return query(path, result, [](const IPathSource &source) {
    constexpr double kInfinity = std::numeric_limits<double>::infinity();
    const auto box = bounds(source).value_or(
        PathBounds{kInfinity, kInfinity, -kInfinity, -kInfinity});
    return flbool_rect{box.m_left, box.m_top, box.m_right, box.m_bottom};
  });
}

flbool_status flbool_winding_at(const flbool_path *path,
                                double x,
                                double y,
                                int32_t *result) {
  return query(path, result, [x, y](const IPathSource &source) {
    return winding_at(source, x, y);
  });
}

flbool_status flbool_contains(const flbool_path *path,
                              double x,
                              double y,
                              int32_t winding,
                              int32_t *result) {
  if (!result) {
    return FLBOOL_NO_RESULT;
  }
  if (!is_within(winding, FLBOOL_NEGATIVE)) {
    return FLBOOL_INVALID_OPTIONS;
  }
  return query(path, result, [=](const IPathSource &source) {
    return contains(source, x, y, WindingOperator(winding));
  });
}
