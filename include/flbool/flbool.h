/* Copyright (C) 2026 Martin Fraga
 * This Source Code is subject to the LGPLv3 license.
 *
 * Author: Martin B. Fraga
 */

/* C API, for C and other languages. Does the same as `fl_boolean_op.h`, which
 * explains what to expect from the results.
 *
 * There is no stable ABI before version 1.0: rebuild programs and bindings for
 * every new version.
 *
 * All functions can be called from several threads at once, as long as nothing
 * frees or changes what another one uses. */

#pragma once

#include <stddef.h>
#include <stdint.h>

#include "fl_export.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Commands of a path, and the points that each has in `coords` */
enum {
  FLBOOL_MOVE_TO = 0,  /* 1: start of a figure */
  FLBOOL_LINE_TO = 1,  /* 1: end */
  FLBOOL_QUAD_TO = 2,  /* 2: control point, end */
  FLBOOL_CUBIC_TO = 3, /* 3: both control points, end */
  FLBOOL_CLOSE = 4     /* 0 */
};

typedef struct {
  const uint8_t *cmds;
  size_t cmd_count;
  const double *coords; /* x and y of every point */
  size_t coord_count;   /* Of numbers, so twice the number of points */
} flbool_path;

typedef enum {
  FLBOOL_OK = 0,
  FLBOOL_NO_RESULT = 1,          /* `result` is null */
  FLBOOL_INVALID_TOLERANCE = 2,  /* Not positive, or not finite */
  FLBOOL_INVALID_COORDINATE = 3, /* NaN, infinite or too large */

  /* Only in C */
  FLBOOL_OUT_OF_MEMORY = 100,
  FLBOOL_INVALID_PATH = 101,   /* Unknown command, or wrong `coord_count` */
  FLBOOL_INVALID_OPTIONS = 102 /* Unknown operator, or not initialized */
} flbool_status;

typedef enum {
  FLBOOL_UNION = 0,
  FLBOOL_INTERSECTION = 1,
  FLBOOL_EXCLUSION = 2,
  FLBOOL_A_WITHOUT_B = 3,
  FLBOOL_B_WITHOUT_A = 4
} flbool_operator;

typedef enum {
  FLBOOL_NON_ZERO = 0,
  FLBOOL_EVEN_ODD = 1,
  FLBOOL_POSITIVE = 2,
  FLBOOL_NEGATIVE = 3
} flbool_winding;

/* See `flbool::BooleanOptions` for details */
typedef struct {
  size_t size; /* Set by `flbool_options_init`, do not change it */

  int32_t op;        /* flbool_operator */
  int32_t winding_a; /* flbool_winding */
  int32_t winding_b; /* flbool_winding */

  int32_t stitch;         /* 0 or 1 */
  int32_t remove_slivers; /* 0 or 1 */

  double flatten_tolerance; /* Relative to `snap_round_tolerance` */

  /* In the units of the paths. The defaults are for units of about a pixel, for
   * anything else multiply all three by the size of a pixel. */
  double simplify_tolerance;
  double snap_round_tolerance;
  double split_quad_tolerance;
} flbool_options;

/* Which part of which curve a segment of the result comes from, see
 * `flbool::SegmentSource` for details */
typedef struct {
  int32_t path;    /* Index into `paths`, or -1 */
  int32_t command; /* Index into `cmds` of that path, or -1 */
  double t0;       /* Part of the curve. `t1` is less than `t0` if the */
  double t1;       /* result has the opposite direction */
} flbool_source;

typedef struct flbool_result flbool_result;

/* Sets the defaults. `size` is sizeof(flbool_options), so that options can be
 * added later without a new function. */
FLBOOL_API void flbool_options_init(flbool_options *opts, size_t size);

/* Performs an operation on any number of paths, or resolves a single one.
 *
 * `opts` can be null for the defaults. On success, `*result` has to be freed
 * with `flbool_result_free`. Otherwise it is null. */
FLBOOL_API flbool_status flbool_boolean_op(const flbool_path *paths,
                                           size_t path_count,
                                           const flbool_options *opts,
                                           flbool_result **result);

/* Path of the result, which owns the arrays */
FLBOOL_API flbool_path flbool_result_path(const flbool_result *result);

/* One source for each command of the result. -1 for moves and closes, which do
 * not come from a curve. */
FLBOOL_API const flbool_source *flbool_result_sources(
    const flbool_result *result);

/* Does nothing if `result` is null */
FLBOOL_API void flbool_result_free(flbool_result *result);

#ifdef __cplusplus
}
#endif
