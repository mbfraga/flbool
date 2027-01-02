/* Copyright (C) 2026 Martin Fraga
 * This Source Code is subject to the LGPLv3 license.
 *
 * Author: Martin B. Fraga
 */

/* Checks the C API from C. Whether results are right in general is up to the
 * tests of the C++ one, which it uses. */

#include <flbool/flbool.h>

#include <math.h>
#include <stdio.h>
#include <string.h>

static int failures = 0;

#define CHECK(condition)                                              \
  do {                                                                \
    if (!(condition)) {                                               \
      ++failures;                                                     \
      fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); \
    }                                                                 \
  } while (0)

static const uint8_t kRect[] = {FLBOOL_MOVE_TO, FLBOOL_LINE_TO, FLBOOL_LINE_TO,
                                FLBOOL_LINE_TO, FLBOOL_CLOSE};
static const double kA[] = {0, 0, 20, 0, 20, 20, 0, 20};
static const double kB[] = {10, 10, 30, 10, 30, 30, 10, 30};
static const double kNans[] = {0, 0, NAN, 0, 20, 20, 0, 20};

static flbool_path rect(const double *coords) {
  const flbool_path path = {kRect, 5, coords, 8, NULL, 0};
  return path;
}

static void test_intersection(void) {
  const flbool_path paths[] = {rect(kA), rect(kB)};
  flbool_options opts;
  flbool_result *result = NULL;
  flbool_path out;
  const flbool_source *sources;
  double area = 0;

  flbool_options_init(&opts, sizeof(opts));
  opts.op = FLBOOL_INTERSECTION;
  CHECK(flbool_boolean_op(paths, 2, &opts, &result) == FLBOOL_OK);
  CHECK(result != NULL);
  if (!result) {
    return;
  }

  /* A square from (10, 10) to (20, 20), with a line to every corner */
  out = flbool_result_path(result);
  CHECK(out.cmd_count == 6);
  CHECK(out.cmds[0] == FLBOOL_MOVE_TO);
  CHECK(out.cmds[5] == FLBOOL_CLOSE);
  CHECK(out.coord_count == 10);
  for (size_t i = 0; i + 3 < out.coord_count; i += 2) {
    area += out.coords[i] * out.coords[i + 3] -
            out.coords[i + 2] * out.coords[i + 1];
  }
  CHECK(fabs(area / 2 - 100) < 1e-6);

  /* Half of the lines come from each path, and are half as long there */
  sources = flbool_result_sources(result);
  CHECK(sources[0].path == -1 && sources[5].path == -1);
  for (size_t i = 1; i < 5; ++i) {
    CHECK(sources[i].path == 0 || sources[i].path == 1);
    CHECK(sources[i].command >= 1 && sources[i].command <= 4);
    CHECK(fabs(sources[i].t1 - sources[i].t0 - 0.5) < 1e-3);
  }
  flbool_result_free(result);
}

static void test_curves(void) {
  static const uint8_t kCmds[] = {FLBOOL_MOVE_TO, FLBOOL_QUAD_TO,
                                  FLBOOL_CUBIC_TO, FLBOOL_CLOSE};
  static const double kCoords[] = {0, 0, 10, -10, 20, 0, 20, 10, 0, 10, 0, 0};
  const flbool_path path = {kCmds, 4, kCoords, 12, NULL, 0};
  flbool_result *result = NULL;
  flbool_path out;

  /* A single path is resolved, which changes nothing here. A null pointer
   * for the options means the defaults. */
  CHECK(flbool_boolean_op(&path, 1, NULL, &result) == FLBOOL_OK);
  if (!result) {
    CHECK(0);
    return;
  }
  out = flbool_result_path(result);
  CHECK(out.cmd_count == 4);
  CHECK(memchr(out.cmds, FLBOOL_QUAD_TO, out.cmd_count) != NULL);
  CHECK(memchr(out.cmds, FLBOOL_CUBIC_TO, out.cmd_count) != NULL);
  CHECK(out.coord_count == 12);
  flbool_result_free(result);
}

/* Upper half of a circle around (0, 0) with a radius of 10 */
static const uint8_t kHalfCmds[] = {FLBOOL_MOVE_TO, FLBOOL_CONIC_TO,
                                    FLBOOL_CONIC_TO, FLBOOL_CLOSE};
static const double kHalfCoords[] = {10, 0, 10, 10, 0, 10, -10, 10, -10, 0};
static const double kHalfWeights[] = {0.70710678118654752, 0.70710678118654752};

static flbool_path half_circle(void) {
  const flbool_path path = {kHalfCmds, 4, kHalfCoords, 10, kHalfWeights, 2};
  return path;
}

static void test_conics(void) {
  const double pi = 3.14159265358979324;
  const flbool_path half = half_circle();
  flbool_path paths[2];
  flbool_options opts;
  flbool_result *result = NULL;
  flbool_path out;
  double area = 0;
  size_t conics = 0;

  CHECK(flbool_signed_area(&half, &area) == FLBOOL_OK);
  CHECK(fabs(area - 50 * pi) < 1e-9);

  /* Cut off one quarter */
  paths[0] = half;
  paths[1] = rect(kA);
  flbool_options_init(&opts, sizeof(opts));
  opts.op = FLBOOL_A_WITHOUT_B;
  CHECK(flbool_boolean_op(paths, 2, &opts, &result) == FLBOOL_OK);
  if (!result) {
    CHECK(0);
    return;
  }
  /* The result can be read again */
  out = flbool_result_path(result);
  CHECK(flbool_signed_area(&out, &area) == FLBOOL_OK);
  CHECK(fabs(area - 25 * pi) < 1e-6);
  for (size_t i = 0; i < out.cmd_count; ++i) {
    conics += out.cmds[i] == FLBOOL_CONIC_TO;
  }
  CHECK(conics == 1 && out.weight_count == 1);
  if (out.weight_count == 1) {
    CHECK(fabs(out.weights[0] - kHalfWeights[0]) < 1e-9);
  }
  flbool_result_free(result);
}

static void test_empty(void) {
  const flbool_path empty = {NULL, 0, NULL, 0, NULL, 0};
  flbool_result *result = NULL;

  CHECK(flbool_boolean_op(NULL, 0, NULL, &result) == FLBOOL_OK);
  CHECK(result != NULL && flbool_result_path(result).cmd_count == 0);
  flbool_result_free(result);

  CHECK(flbool_boolean_op(&empty, 1, NULL, &result) == FLBOOL_OK);
  CHECK(result != NULL && flbool_result_path(result).cmd_count == 0);
  flbool_result_free(result);

  flbool_result_free(NULL);
}

static void check_error(const flbool_path *paths,
                        size_t count,
                        const flbool_options *opts,
                        flbool_status expected) {
  int unused = 0;
  flbool_result *result = (flbool_result *)&unused; /* Has to be replaced */
  CHECK(flbool_boolean_op(paths, count, opts, &result) == expected);
  CHECK(result == NULL);
}

static void test_errors(void) {
  static const double kBadWeights[] = {1, 0};
  static const uint8_t kUnknown[] = {FLBOOL_MOVE_TO, 6};
  flbool_options opts;
  flbool_path path = rect(kA);

  CHECK(flbool_boolean_op(&path, 1, NULL, NULL) == FLBOOL_NO_RESULT);

  /* Paths */
  check_error(NULL, 1, NULL, FLBOOL_INVALID_PATH);
  path.coord_count = 7;
  check_error(&path, 1, NULL, FLBOOL_INVALID_PATH);
  path.coord_count = 10;
  check_error(&path, 1, NULL, FLBOOL_INVALID_PATH);
  path = rect(NULL);
  check_error(&path, 1, NULL, FLBOOL_INVALID_PATH);
  path = rect(kA);
  path.cmds = NULL;
  check_error(&path, 1, NULL, FLBOOL_INVALID_PATH);
  path = rect(kA);
  path.cmds = kUnknown;
  path.cmd_count = 2;
  path.coord_count = 2;
  check_error(&path, 1, NULL, FLBOOL_INVALID_PATH);
  path = rect(kNans);
  check_error(&path, 1, NULL, FLBOOL_INVALID_COORDINATE);

  /* Weights */
  path = half_circle();
  path.weight_count = 1;
  check_error(&path, 1, NULL, FLBOOL_INVALID_PATH);
  path.weight_count = 3;
  check_error(&path, 1, NULL, FLBOOL_INVALID_PATH);
  path = half_circle();
  path.weights = NULL;
  check_error(&path, 1, NULL, FLBOOL_INVALID_PATH);
  path = half_circle();
  path.weights = kBadWeights;
  check_error(&path, 1, NULL, FLBOOL_INVALID_COORDINATE);

  /* Options */
  path = rect(kA);
  memset(&opts, 0, sizeof(opts)); /* Not initialized */
  check_error(&path, 1, &opts, FLBOOL_INVALID_OPTIONS);
  flbool_options_init(&opts, sizeof(opts));
  opts.op = 5;
  check_error(&path, 1, &opts, FLBOOL_INVALID_OPTIONS);
  flbool_options_init(&opts, sizeof(opts));
  opts.winding_a = -1;
  check_error(&path, 1, &opts, FLBOOL_INVALID_OPTIONS);
  flbool_options_init(&opts, sizeof(opts));
  opts.snap_round_tolerance = 0;
  check_error(&path, 1, &opts, FLBOOL_INVALID_TOLERANCE);
}

/* A program that was built when `op` was the last option */
static void test_older_options(void) {
  const size_t size = offsetof(flbool_options, winding_a);
  const flbool_path paths[] = {rect(kA), rect(kA)};
  flbool_options opts;
  flbool_result *result = NULL;

  memset(&opts, 0xff, sizeof(opts));
  flbool_options_init(&opts, size);
  CHECK(opts.op == FLBOOL_UNION);
  CHECK(opts.winding_a == -1); /* Not touched */

  opts.op = FLBOOL_EXCLUSION;
  CHECK(flbool_boolean_op(paths, 2, &opts, &result) == FLBOOL_OK);
  CHECK(result != NULL && flbool_result_path(result).cmd_count == 0);
  flbool_result_free(result);
}

static void test_clip_lines(void) {
  static const uint8_t kLine[] = {FLBOOL_MOVE_TO, FLBOOL_LINE_TO};
  static const double kCoords[] = {-10, 5, 30, 5};
  const flbool_path line = {kLine, 2, kCoords, 4, NULL, 0};
  const flbool_path area = rect(kA);
  flbool_result *result = NULL;
  flbool_path out;
  const flbool_source *sources;

  CHECK(flbool_clip_lines(&line, &area, FLBOOL_INSIDE, NULL, &result) ==
        FLBOOL_OK);
  CHECK(result != NULL);
  if (result) {
    out = flbool_result_path(result);
    CHECK(out.cmd_count == 2 && out.coord_count == 4);
    if (out.cmd_count == 2 && out.coord_count == 4) {
      CHECK(out.cmds[0] == FLBOOL_MOVE_TO && out.cmds[1] == FLBOOL_LINE_TO);
      CHECK(fabs(out.coords[0]) < 1e-6 && fabs(out.coords[2] - 20) < 1e-6);
      sources = flbool_result_sources(result);
      CHECK(sources[0].path == -1);
      CHECK(sources[1].path == 0 && sources[1].command == 1);
      CHECK(fabs(sources[1].t0 - 0.25) < 1e-3);
      CHECK(fabs(sources[1].t1 - 0.75) < 1e-3);
    }
    flbool_result_free(result);
  }

  /* One part on each side */
  CHECK(flbool_clip_lines(&line, &area, FLBOOL_OUTSIDE, NULL, &result) ==
        FLBOOL_OK);
  CHECK(result != NULL && flbool_result_path(result).cmd_count == 4);
  flbool_result_free(result);
}

static void check_clip_error(const flbool_path *lines,
                             const flbool_path *area,
                             int32_t side,
                             const flbool_options *opts,
                             flbool_status expected) {
  int unused = 0;
  flbool_result *result = (flbool_result *)&unused; /* Has to be replaced */
  CHECK(flbool_clip_lines(lines, area, side, opts, &result) == expected);
  CHECK(result == NULL);
}

static void test_clip_errors(void) {
  const flbool_path path = rect(kA);
  const flbool_path invalid = rect(NULL);
  const flbool_path nan_path = rect(kNans);
  flbool_options opts;

  CHECK(flbool_clip_lines(&path, &path, FLBOOL_INSIDE, NULL, NULL) ==
        FLBOOL_NO_RESULT);
  check_clip_error(NULL, &path, FLBOOL_INSIDE, NULL, FLBOOL_INVALID_PATH);
  check_clip_error(&path, NULL, FLBOOL_INSIDE, NULL, FLBOOL_INVALID_PATH);
  check_clip_error(&invalid, &path, FLBOOL_INSIDE, NULL, FLBOOL_INVALID_PATH);
  check_clip_error(&path, &invalid, FLBOOL_INSIDE, NULL, FLBOOL_INVALID_PATH);
  check_clip_error(&path, &nan_path, FLBOOL_INSIDE, NULL,
                   FLBOOL_INVALID_COORDINATE);
  check_clip_error(&path, &path, -1, NULL, FLBOOL_INVALID_OPTIONS);
  check_clip_error(&path, &path, 2, NULL, FLBOOL_INVALID_OPTIONS);

  flbool_options_init(&opts, sizeof(opts));
  opts.winding_a = 4;
  check_clip_error(&path, &path, FLBOOL_INSIDE, &opts, FLBOOL_INVALID_OPTIONS);
  flbool_options_init(&opts, sizeof(opts));
  opts.snap_round_tolerance = 0;
  check_clip_error(&path, &path, FLBOOL_INSIDE, &opts,
                   FLBOOL_INVALID_TOLERANCE);
}

static void test_has_area(void) {
  const double touching[] = {20, 0, 40, 0, 40, 20, 20, 20};
  flbool_path paths[2];
  flbool_options opts;
  int32_t has_area = -1;

  paths[0] = rect(kA);
  paths[1] = rect(kB);
  flbool_options_init(&opts, sizeof(opts));
  opts.op = FLBOOL_INTERSECTION;
  CHECK(flbool_has_area(paths, 2, &opts, &has_area) == FLBOOL_OK);
  CHECK(has_area == 1);
  paths[1] = rect(touching);
  CHECK(flbool_has_area(paths, 2, &opts, &has_area) == FLBOOL_OK);
  CHECK(has_area == 0);
  CHECK(flbool_has_area(paths, 2, NULL, &has_area) == FLBOOL_OK);
  CHECK(has_area == 1);
  CHECK(flbool_has_area(NULL, 0, NULL, &has_area) == FLBOOL_OK);
  CHECK(has_area == 0);

  /* Errors do not write anything */
  has_area = -1;
  CHECK(flbool_has_area(paths, 2, NULL, NULL) == FLBOOL_NO_RESULT);
  CHECK(flbool_has_area(NULL, 1, NULL, &has_area) == FLBOOL_INVALID_PATH);
  paths[1] = rect(kNans);
  CHECK(flbool_has_area(paths, 2, NULL, &has_area) ==
        FLBOOL_INVALID_COORDINATE);
  opts.op = 5;
  CHECK(flbool_has_area(paths, 2, &opts, &has_area) == FLBOOL_INVALID_OPTIONS);
  CHECK(has_area == -1);
}

static void test_queries(void) {
  static const double kReversed[] = {0, 0, 0, 20, 20, 20, 20, 0};
  const flbool_path path = rect(kB);
  const flbool_path reversed = rect(kReversed);
  const flbool_path empty = {NULL, 0, NULL, 0, NULL, 0};
  double area = -1;
  flbool_rect box = {0, 0, 0, 0};
  int32_t count = -5;

  CHECK(flbool_signed_area(&path, &area) == FLBOOL_OK);
  CHECK(fabs(area - 400) < 1e-9);
  CHECK(flbool_signed_area(&reversed, &area) == FLBOOL_OK);
  CHECK(fabs(area + 400) < 1e-9);
  CHECK(flbool_signed_area(&empty, &area) == FLBOOL_OK);
  CHECK(area == 0);

  CHECK(flbool_bounds(&path, &box) == FLBOOL_OK);
  CHECK(box.left == 10 && box.top == 10 && box.right == 30 && box.bottom == 30);
  CHECK(flbool_bounds(&empty, &box) == FLBOOL_OK);
  CHECK(isinf(box.left) && isinf(box.top) && box.left > 0 && box.top > 0);
  CHECK(isinf(box.right) && isinf(box.bottom) && box.right < 0 &&
        box.bottom < 0);

  CHECK(flbool_winding_at(&path, 15, 20, &count) == FLBOOL_OK);
  CHECK(count == 1);
  CHECK(flbool_winding_at(&reversed, 5, 10, &count) == FLBOOL_OK);
  CHECK(count == -1);
  CHECK(flbool_winding_at(&path, 5, 20, &count) == FLBOOL_OK);
  CHECK(count == 0);

  CHECK(flbool_contains(&reversed, 5, 10, FLBOOL_NON_ZERO, &count) ==
        FLBOOL_OK);
  CHECK(count == 1);
  CHECK(flbool_contains(&reversed, 5, 10, FLBOOL_POSITIVE, &count) ==
        FLBOOL_OK);
  CHECK(count == 0);
}

static void test_query_errors(void) {
  const flbool_path path = rect(kA);
  const flbool_path invalid = rect(NULL);
  double area = -1;
  flbool_rect box = {1, 2, 3, 4};
  int32_t count = -5;

  CHECK(flbool_signed_area(&path, NULL) == FLBOOL_NO_RESULT);
  CHECK(flbool_bounds(&path, NULL) == FLBOOL_NO_RESULT);
  CHECK(flbool_winding_at(&path, 0, 0, NULL) == FLBOOL_NO_RESULT);
  CHECK(flbool_contains(&path, 0, 0, FLBOOL_NON_ZERO, NULL) ==
        FLBOOL_NO_RESULT);

  CHECK(flbool_signed_area(NULL, &area) == FLBOOL_INVALID_PATH);
  CHECK(flbool_signed_area(&invalid, &area) == FLBOOL_INVALID_PATH);
  CHECK(flbool_bounds(&invalid, &box) == FLBOOL_INVALID_PATH);
  CHECK(flbool_winding_at(&invalid, 0, 0, &count) == FLBOOL_INVALID_PATH);
  CHECK(flbool_contains(&invalid, 0, 0, FLBOOL_NON_ZERO, &count) ==
        FLBOOL_INVALID_PATH);
  CHECK(flbool_contains(&path, 0, 0, 4, &count) == FLBOOL_INVALID_OPTIONS);
  CHECK(flbool_contains(&path, 0, 0, -1, &count) == FLBOOL_INVALID_OPTIONS);

  /* Nothing is written */
  CHECK(area == -1 && box.left == 1 && box.bottom == 4 && count == -5);
}

int main(void) {
  test_intersection();
  test_curves();
  test_conics();
  test_empty();
  test_errors();
  test_older_options();
  test_clip_lines();
  test_clip_errors();
  test_has_area();
  test_queries();
  test_query_errors();
  return failures > 0;
}
