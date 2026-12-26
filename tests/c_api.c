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

static flbool_path rect(const double *coords) {
  const flbool_path path = {kRect, 5, coords, 8};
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
  const flbool_path path = {kCmds, 4, kCoords, 12};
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

static void test_empty(void) {
  const flbool_path empty = {NULL, 0, NULL, 0};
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
  static const uint8_t kUnknown[] = {FLBOOL_MOVE_TO, 5};
  const double nans[] = {0, 0, NAN, 0, 20, 20, 0, 20};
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
  path = rect(nans);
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

int main(void) {
  test_intersection();
  test_curves();
  test_empty();
  test_errors();
  test_older_options();
  return failures > 0;
}
