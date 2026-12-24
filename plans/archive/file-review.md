# File review

Going through every tracked file together, one at a time, looking for bugs and
cleanup. Listed so that a file mostly comes after the ones it depends on.

- Check a file once we have reviewed it and its findings are fixed or written down.
- Put findings under the file as nested checkboxes: `- [ ] bug: ...` or
  `- [ ] cleanup: ...`, with a line number.
- **V** means `src/CMakeLists.txt` marked the file as validated (`#V`).
  Some of those have had bug fixes since, so they are still listed.
- Line counts are from `0cd6db4`.

## 1. Foundations

- [x] `src/fl_types.h` (41) **V**
  - [x] cleanup: :25 `FL_NOOP` is never used.
  - [x] cleanup: :37 `e_FL_END_BRANCH` is never returned or handled. The only
        user, `PathGraph::forEachNode`, is a flat loop with no branches.
  - [x] cleanup: :29-34 the comment describes a recursive visit that does not
        exist, and has typos ("vist", "not further"; :24 "succes").
  - [x] cleanup: :8 `<stdint.h>` should be `<cstdint>`; :42 no newline at end of
        file or namespace comment.
- [x] `src/fl_assert.h` (70) **V**
  - [x] bug: :69 the disabled `FL_ASSERT` ends in `;`, so
        `if (x) FL_ASSERT(y); else ...` does not compile with asserts off.
  - [x] cleanup: :40-56 `GET_ASSERT_MACRO`, `ASSERT_NO_MSG`, `ASSERT_WITH_MSG` and
        `DEBUG_BREAK` have no `FL_` prefix and can clash with other macros.
  - [x] cleanup: :58-60 the comment mentions `set_runtime_assert_halt()`, which
        does not exist, and says asserts are always on in release. They are only
        on with `FL_ENABLE_RUNTIME_ASSERTS`.
  - [x] cleanup: :27 `handle_runtime_assert` never returns: mark `[[noreturn]]`.
  - [x] decide: `FL_ENABLE_RUNTIME_ASSERTS` is ON by default, so a failed assert
        in a release build kills the program using the library.
        Decided: turn it off before a release, keep it ON until then. Now off,
        but the presets turn it on.
- [x] `src/fl_math.h` (107) **V**
  - [x] cleanup: :66 `solve_quadratic` says `a != 0` is required, but callers do
        pass 0. That works (one root is infinite, the other is right) unless
        `half_b` is 0 too, which gives NaN. Return `nullopt` there and document it.
  - [x] cleanup: :19 `FL_EPSILON_OFFSET_QUAD` is never used.
  - [x] cleanup: :42 `rescaled_t` is `std::lerp` with the arguments reordered. It
        has one user, everything else calls `std::lerp`.
  - [x] cleanup: :38 `std::swap` without `<utility>`.
  - [x] cleanup: comments: :7 "wholely lincensed", :29 mentions fireloom.
  - note: :75 an exact tangent can round to `d < 0` and give no roots (17% of
        random tangents tested). Harmless if a touch without a crossing needs no
        vertex. Keep in mind for `fl_intersect_util.h`.
  - note: :30 the 1e-10 epsilon is absolute, so past coordinates of about 1e6
        it is an exact compare.
- [x] `src/fl_flags.h` (138) **V**
  - [x] cleanup: deleted. The only user was `Node`, with one flag, which is now
        `bool mActive`.
- [x] `src/fl_geometry.h` (267) **V**
  - [x] bug: :185 `equals` compares bits, so `-0.0 != 0.0`. `round(-0.3)` is
        `-0.0`, so a shared edge that snaps to an axis from both sides is not
        matched, and zero-area pieces are left in the result. Repro: `A = rect
        0,0 20x20` and the same rect with `-0.0` for each 0: exclusion and both
        differences give 4-6 commands instead of none. Comparing with `==` fixes
        it. Areas were still right in all cases tried.
        Now has a test in `boolean_op_winding.t.cc`.
  - [x] cleanup: :202 `round` has the comment of `epsilon_equals`. :261 says
        `lexicographically_less` is not a strict weak order, but for finite
        points it is. :7 "wholely lincensed".
  - [x] cleanup: :65 a default `Rect` is uninitialized, unlike `Point`.
  - [x] cleanup: :128 `containsPoint` casts bools to int and compares with 0.
  - [x] cleanup: `<cmath>` is not included directly (nor `<bit>`, if
        `bit_equals` stays).
  - note: :135 `intersects` is false for flat rects. Fine today, the only caller
    pads its bounds first. Added a comment.
  - [x] bug: :264 `std::tie` without `<tuple>`. With `-DNDEBUG` and asserts off
        the library does not compile; otherwise `<iostream>` in `fl_assert.h`
        hides it. `fl_curve_base_types.h:38` has the same problem.

## 2. Curves

- [x] `src/fl_bezier.h` (336) **V**
  - note: splitting, reversing, derivatives and bounds match brute force on 40k
    random quads and cubics.
  - [x] cleanup: :26 `in_parameter_range` and :102 `Bezier2::coefficients` are
        never used.
  - [x] cleanup: :324 the comment says closest time. `closestForwardT` returns the
        first time within 1e-4 of `pt`, or -1 if there is none.
  - [x] cleanup: :11 `<cmath>` and `<utility>` are not included directly.
  - [x] license: :6 adapted from redgeometry (MIT), but the repo does not have its
        copyright and license text. Same for Blend2D (Zlib) in `fl_math.h`
        and `fl_geometry.h`. Added `THIRD_PARTY_LICENSES`.
- [x] `src/fl_bezier.cc` (257) **V**
  - [x] bug: :234 `closestForwardT` sorts all 5 slots, including unset ones, so
        garbage can push out real candidates. Missed 127 of 200k points on the
        curve.
  - [x] bug: :39 there is room for 5 candidates, but it needs 7 (5 roots and 2
        endpoints). Aborts with asserts on, drops candidates with them off.
        Tried on a copy: 7 zeroed slots and sorting only `m_count` finds all 200k,
        clean under ASan/UBSan.
  - note: neither affected results. The only caller, `calculateMatch` in
    `fl_path_graph_cookie_util.cc`, was never used and is now removed.
  - [x] cleanup: :56 says two Newton steps, the code does 3. :230 says t=0, the
        code uses `startT`. :239 compares int with size_t.
- [x] `src/fl_curve_base_types.h` (133) **V**
  - note: no bugs found. Compiles on its own, with and without `NDEBUG`.
  - [x] cleanup: :34-41 the `IndexPair` operators are never used. Without them
        `<tuple>` is not needed either.
  - [x] cleanup: :54, :64-69 the one-value constructor and `==`/`!=` of
        `IntegralInterval` are never used. :76 `size()` is not either, but
        `fl_stable_snap_round.cc:132` computes it by hand and should call it.
  - [x] cleanup: :118 `CoordsWithT::line_to` is never used, and of `PathCmd`
        only `MOVE_TO` and `QUAD_TO` are.
  - [x] cleanup: comments: :32 just says "Index", :47 does not say that the end
        is exclusive, :85 and :95 "indicies".
- [x] `src/fl_curve.h` (205) **V**
  - [x] bug: :159 `compare` returns `e_DIFFERENT` for a closed cubic and its
        reverse: the endpoints match both ways, and it only checked the first.
        Pieces of the two would not be stitched. No change in the output of 2000
        random ops, so rare if it happens at all. Now has a test in
        `path_graph.t.cc`.
  - [x] cleanup: :84 the constructor takes any type, so `Curve b(a)` does not
        compile if `a` is not const, and `is_constructible_v<Curve, int>` is
        true. It takes a `CurveData` now.
  - [x] cleanup: :97-109, :131 `p0`, `pn`, `segment`, `boundingBox` and `split_at`
        are never used.
  - [x] cleanup: `<type_traits>` and `<utility>` are not included directly.
  - [x] cleanup: comments: :28-29 "command point" should be "control point". :140
        does not say that `split_between` swaps the times if `t1 < t0`.
- [x] `src/fl_line_or_mono_quad.h` (74) **V**
  - note: `intersect_monotonic_runs` needs the quads to be monotonic within 1e-6
    px. They are: at most 3.3e-8 px off in 65M quads, from random quads and
    cubics at the default tolerances.
  - [x] cleanup: :19 the default constructor, :23 `is_point`, :32 `is_quad` and
        :60-69 `make_line`/`make_quad` are never used.
  - [x] cleanup: `fl_stable_snap_round.cc:725` picks between `as_line()` and
        `segment()`, but `segment()` already returns the line if it is one.
  - [x] cleanup: :14 the comment does not say who ensures monotonicity.
- [x] `src/fl_intersect_util.h` (139) **V**
  - [x] cleanup: :65-135 `intersectQuadWithSegment`, `IntersectionResult` and
        `is_point_on_segment` are never used. Two of them were also defined in a
        header without `inline`.
  - [x] check: :34, :49 `epsilon_equals` on areas does skip very short and nearly
        parallel segments, but that is harmless: where they cross they are at most
        about 1e-5 px apart, and their endpoints are pixels already. With an exact
        compare, 10 of 60k random ops change, all within rounding.
  - [x] cleanup: `<optional>` and `<cmath>` are not included directly, `<vector>`
        is not needed. The comment was not sure that skipping segments with a
        shared endpoint is ok: it is, flattened vertices are added as pixels too.
  - note: compared with 128-bit floats on 16M segment pairs. Points are within
    1.5e-10 px of both segments, and crossings missed for other reasons than the
    epsilon are within 5e-6 px of an endpoint.
- [x] `src/fl_path_flatten.h` (87) **V**
  - [x] bug: :42 for huge curves the number of steps does not fit in an `int`
        (undefined behaviour), and the curve became a single line. Only from about
        1e13 px with the smallest tolerance, so not with sane input.
  - [x] cleanup: :24 `fix_step` is never used.
  - [x] cleanup: :28 `flatten_quad_incremental` is always called with times 0 and
        1. Merged into `flatten_curve_incremental`.
  - [x] cleanup: :28, :78 functions defined in a header without `inline`.
        `<algorithm>` and `<cmath>` are not included directly.
  - note: the error never exceeds the tolerance, unless the limit of 1024 steps is
    reached. With the default options that takes a quad of roughly 4000 units, and
    quads are split at 100 units before that. Cubics are not split like that, but
    are normally cut into much smaller quads.
- [x] `src/fl_path_simplify.h` (134) **V**
  - [x] bug: :85 a cubic could be split 64 levels deep, so into up to 2^64 quads. A
        simplify tolerance of 0, or huge coordinates (1e200), used up all memory.
        Now 12 levels, which is enough for errors of 1e10 times the tolerance.
  - [x] bug: :33, :41 an axis counted as linear if it was within 1e-6 units, so
        quads of about 1e-4 units or smaller were not always split into monotonic
        ones. Now an exact compare.
  - [x] cleanup: :72 `step_vector` is never used, and its last sign looks wrong
        (`- v1`, `Bezier3::derivative_coefficients` has `+ v1`). Removed.
  - [x] cleanup: :116, :127 functions defined in a header without `inline`.
        `<algorithm>` is not included directly. :29 allocates for at most 4 times.
  - [x] cleanup: :124 the comment did not say how far off the tolerance can be. The
        largest error is 32/27 (1.185) of the measured one, also in 100k random
        cubics.

## 3. Public API

- [x] `include/flbool/fl_base_types.h` (67) **V**
  - [x] bug: :47 `with_pixel_tolerance` scaled `m_flatten_tolerance`, but that is
        already relative to the snap round tolerance. The same 100 pairs of
        circles took 7x longer at a pixel size of 0.001, and had a 16x larger
        area error at 100. Now always 2, as it was for a pixel size of 1. Has a
        test in `boolean_op_winding.t.cc`.
  - [x] bug: a snap round tolerance of 0 or NaN, or a flatten tolerance that is 0,
        negative or NaN, aborts with asserts on. With them off, such a snap round
        tolerance gives an empty result and still returns 0. `boolean_op` now
        returns -1 for those, and for a negative or infinite snap round tolerance.
        Has a test. The other two tolerances accept anything.
  - [x] cleanup: :57-65 units and meaning of most tolerances were not documented.
- [x] `include/flbool/fl_path_source.h` (39) **V**
  - [x] cleanup: :12 the comment had sink and algorithm the wrong way around.
  - [x] cleanup: :33 the library never called `number_of_commands`, but every
        source had to implement it. Removed, which changes the API.
- [x] `include/flbool/fl_boolean_op.h` (147) **V**
  - [x] bug: :113 with more than two paths, `m_winding_opA` was also applied to the
        previous result, which has its own direction. With `Negative`, a union of
        three rects lost the first two. Results are now read as `NonZero`. Has a
        test.
  - [x] cleanup: typos, and :70, :93 said that there are no benchmarks or tests.
        :133 did not say that a single path is written without applying winding.
  - [x] bug: NaN or infinite coordinates aborted with asserts on, and gave garbage
        with them off. So did finite ones that overflow in pixels (1e307).
        `boolean_op` now returns -1 if any is over 1e14 pixels, see
        `fl_stable_snap_round.cc`.
        Has a test. A single path is copied as is, so it is not checked.
  - [x] decide: :99-103 the note on AI use was out of date. Updated.

## 4. Path graph

- [x] `src/fl_path_graph_storage.h` (215)
  - [x] cleanup: :27, :94-102, :115-141, :197 `activate`, `curve_for`,
        `activateNode`, `activateEdge` and `clearAt` are never used.
  - [x] cleanup: `<utility>` is not included directly.
- [x] `src/fl_path_graph_storage.cc` (124)
  - [x] cleanup: `GraphBuilder` did not mark its functions `override`, and did not
        say where drawing without a `move_to` starts.
  - [x] bug: :75 a point within 1e-10 units of the start closed the figure. With a
        snap round tolerance of 1e-12 and shapes of 100 pixels, over 80% of
        random ops were wrong. Now an exact compare. Has a test.
- [x] `src/fl_path_graph.h` (95)
  - [x] cleanup: :61 `curveFor`, `empty`, `simpleValidate`, `replaceEdgeCtrl` and
        two functions of `EdgePath` are never used.
        `updateAdjacencyAnglesForNode` was not even defined.
  - [x] cleanup: `rectify` of `connectNodes` was always false, and its comment said
        that it does not work well. Removed.
  - [x] cleanup: `write_to_sink` was not const. `mAdjacyList` typo.
  - [x] cleanup: only tests used `removeNode`, `removeEdge`, `edgesBetweenNodes`,
        `numberOfEdges` and `forEachNode`. Removed, along with `VisitRes` and the
        check for duplicate lines in `connectNodes`.
- [x] `src/fl_path_graph.cc` (699)
  - note: `findAllPaths` is right on 200k random graphs: every edge is in one path,
    paths are contiguous, and all are closed if the input is.
  - [x] cleanup: `findAllPaths` handled segments that run against their edges, and
        ways of closing a path, that cannot happen. Same output on those graphs.
  - [x] cleanup: `Junction` and some variables were never used. `M_PI` is not
        standard. `<cmath>`, `<optional>`, `<utility>` and `<variant>` are not
        included directly. Local structs are now in an anonymous namespace.

## 5. Edge store and snap rounding

- [x] `src/fl_snap_round_pixels.h` (82) **V**
  - [x] bug: :30 `isPin` had an epsilon in units, so with a snap round tolerance of
        1e-10 every point within a pixel was a pin. Now 1e-8 pixels, which is what
        it was for the default tolerance.
  - [x] cleanup: :45, :63 functions defined in a header without `inline`.
        `<cstdint>`, `<iterator>` and `<utility>` are not included directly.
- [x] `src/fl_edge_store.h` (171) **V**
  - [x] cleanup: :109 the default tolerances were never used.
- [x] `src/fl_edge_store.cc` (350) **V**
  - [x] bug: :32, :49, :64, :125 dropped segments shorter than 1e-10. If their ends
        round to different pixels, that leaves an open figure, also with the
        default options. 400 of 2000 shapes made for this had one, now 0. Only
        segments without any length are dropped now. Has a test.
  - [x] bug: :181 the number of pieces of a huge quad had no limit. 1e10 units wide
        ran out of memory, 1e12 did not fit in an `int`. Now at most 1024 pieces.
        Has a test.
  - [x] cleanup: :16-21 `kClampCoord` is never used.
  - [x] check: :335 the extra segment is not needed, flattened quads always end at
        the end of the quad. Removed.
  - [x] cleanup: :57 `add_prescaled_segment` is `add_segment` with a precision of 1.
        :184 removed the disabled way of splitting quads: pieces would not share
        their endpoints exactly.
- [x] `src/fl_edge_sweep_event.h` (205): TODO doubts its epsilon compare
  - [x] bug: :138, :149 the TODO is right: `epsilon_equals` on an area in user
        units is wrong for a fine grid. With a snap round tolerance of 1e-6 and
        shapes of 0.01 units (the default setup scaled by 1e-4), 189 of 1500 quad
        ops and 340 of 1500 cubic ops are wrong, with many open figures. `sa == 0`
        gives 0 for both, also at 1e-4 units, and identical output for 60k normal
        ops. Now has a test in `boolean_op_winding.t.cc`.
  - [x] bug: :34 aborted on `is_point()` with a snap round tolerance of 1e-10. Now
        an exact compare. Together with `isPin` and the dropped segments, that
        makes grids down to 1e-12 give the same results as the default one (49 of
        300 pairs were wrong). Has a test.
  - [x] cleanup: :56 `orig_segment_equals` is never used. :74-121 commented-out code.
- [x] `src/fl_stable_snap_round.h` (69) **V**
  - [x] cleanup: :37-40 unused functions. `run_partial` had an unused parameter, and
        nothing used the intersections that it returned.
- [x] `src/fl_stable_snap_round.cc` (775) **V**
  - [x] bug: the margin of 1e-6 in `intersect_monotonic_runs` is lost to rounding
        for huge coordinates. Quads then missed axis-aligned lines: 56 of 300 wrong
        around 1e14 pixels, now 0. Past 2.5e14 a few are still wrong, as doubles
        are too coarse there, so `boolean_op` rejects anything over 1e14 pixels
        (1e12 units by default).
  - [x] cleanup: removed the old versions behind `kNewProcessAlgo` and
        `kNewPixelIntersectionAlgo`, which were never compiled in.
  - [x] cleanup: removed the disabled Bentley-Ottmann sweep. It was incomplete, and
        finding intersections is not the bottleneck.

## 6. Boolean op

- [x] `src/fl_path_graph_cookie_util.h` (25)
  - [x] cleanup: no `#pragma once`, and the comment mentioned an `originalSource`
        that does not exist.
- [x] `src/fl_path_graph_cookie_util.cc` (645)
  - [x] bug: stitching could leave figures open. `pushEdge` added the node of a
        stitched loop twice, as it starts and ends there. Also happened with
        the default options: 3 of 2000 ops on cubics of 200 units.
  - [x] bug: in curves only a few pixels wide, the end of a curve could be stitched
        to its start, as the 4 pixel gap was also allowed back in time. That
        removed whole regions. Both have tests in `boolean_op_winding.t.cc`.
  - [x] cleanup: :450 `FL_ASSERT(true)` never fires, now `false`. Not reached by
        any test.
  - note: the gap of 4 pixels can still skip a dropped loop of that size. With 1
        pixel, the largest area difference with unstitched output goes from 12%
        to 7% of a 5x5 px box, for about 1% more commands. No difference at
        normal sizes.
  - [x] bug: :317 curves counted as the same one within 1e-10 units, so on a very
        fine grid different curves could be stitched. Now 1e-8 pixels, which is
        the same for the default grid. Has a test.
  - [x] cleanup: rewritten without the unused and commented-out partial matching,
        and without handling edges that have no cookie, as there are none. Same
        output for 30k random ops.
  - [x] cleanup: `Bezier3::closestForwardT` was only used by its test. Removed, with
        its root solver and `dot_product`. For partial matching ("Better stitching"
        in `TODO.md`) it can be found in `7a3d543`.
- [x] `src/fl_boolean_op_priv.h` (17)
  - note: nothing found. Only `fl_boolean_op.cc` and two tests use it.
- [x] `src/fl_boolean_op.cc` (316)
  - note: no wrong points in 40k random polygon ops with every operator and winding
    operator, half of them with three paths.
  - [x] bug: :340 a snap round tolerance below about 5.6e-309 was accepted, but its
        inverse is infinite. Aborts with asserts on, gives an empty result and
        returns 0 with them off. Now returns -1. Has a test.
  - [x] cleanup: :64 `is_inc_out_boolean` had separate formulas for each operator,
        and others in a comment. All were right, but it is simpler to check if
        each side is inside of the result. Same output for 20k random ops.
  - [x] cleanup: :53 disabled code for a custom winding operator. `<iterator>`,
        `<optional>` and `fl_assert.h` are not included directly. :27, :128
        helpers are now in an anonymous namespace. :274 needless scope, and :296
        an event was called `index`.

## 7. Tests

Skipped: not worth a file by file review.

- [ ] `tests/main.cc` (2)
- [ ] `tests/snap_round_pixels.t.cc` (212)
- [ ] `tests/snap_round_segments.t.cc`: was missing from this list
- [ ] `tests/edge_sweep_event.t.cc` (11)
- [ ] `tests/edge_store.t.cc` (68): only writes PNGs, no assertions
- [ ] `tests/path_graph.t.cc` (117)
- [ ] `tests/simple_boolean_ops.t.cc` (130): only writes PNGs, no assertions
- [ ] `tests/boolean_op_winding.t.cc` (441)
- [ ] `tests/boolean_ops_bench.t.cc` (111)
  - note: careful when timing repeated calls. glibc may return memory to the system
    after each one, which can make unions of 150 to 300 points look 15% slower.
    Compare first calls, or set `MALLOC_MMAP_THRESHOLD_` and
    `MALLOC_TRIM_THRESHOLD_`.

## 8. Test tools

Skipped: not worth a file by file review.

- [ ] `tools/common/include/testutil_path_traverser.h` (61)
- [ ] `tools/common/src/testutil_path_traverser.cc` (189)
- [ ] `tools/common/include/testutil_path_graph_utils.h` (28)
- [ ] `tools/common/src/testutil_path_graph_utils.cc` (172)
  - [x] bug: in `graph_to_path` the `QUAD` case fell through to `CUBIC`, which
        added an extra line. Has a test in `path_graph.t.cc`.
- [ ] `tools/common/include/testutil_image_context.h` (60)
- [ ] `tools/common/src/testutil_image_context.cc` (152)
- [ ] `tools/common/include/testutil_svg_parser.h` (17)
- [ ] `tools/common/src/testutil_svg_parser.cc` (418)
- [ ] `tools/tester/src/main.cc` (185)

## 9. Conformance

Skipped: not worth a file by file review.

- [ ] `conformance/README.md` (91)
- [ ] `conformance/boolcases.h` (117)
- [ ] `conformance/format.cc` (349)
- [ ] `conformance/verify.cc` (387)
- [ ] `conformance/runner.cc` (486)
- [ ] `conformance/subject_flbool.cc` (116)
- [ ] `conformance/subject_boost_polygon.cc` (148)
- [ ] `conformance/cases/basic.cases` (76)
- [ ] `conformance/cases/curves.cases` (111)
- [ ] `conformance/cases/degenerate.cases` (98)
- [ ] `conformance/cases/fill_rules.cases` (97)
- [ ] `conformance/cases/precision.cases` (65)
  - note: `circle-rotated-onto-itself` is MESSY for `a-b` and `b-a`: slivers thinner
    than the tolerance. Accepted as rounding, only fails with `--strict`.
- [ ] `conformance/cases/touching.cases` (106)

## 10. Build, config and docs

- [x] `CMakeLists.txt` (78)
  - [x] bug: :17 always overwrote `CMAKE_INSTALL_PREFIX`, so
        `-DCMAKE_INSTALL_PREFIX` was ignored. Now `<build>/install` is only the
        default, and only if flbool is the top level project.
  - [x] bug: without `CMAKE_BUILD_TYPE` the library was built without any
        optimization. Now `Release` by default, if it is the top level project.
  - [x] cleanup: :34 `ctest` did not run the unit tests.
  - [x] cleanup: :40-75 the TODO list was mostly done items. Moved what is left to
        `TODO.md`.
- [x] `cmake/FetchDependencies.cmake` (44)
  - [x] bug: :13, :30, :40 used the latest `master` of each dependency, so a build
        could break at any time. Pinned to the versions in use.
  - [x] cleanup: :3-8, :17-19 commented-out asmjit code.
- [x] `src/CMakeLists.txt` (97)
  - [x] bug: :61, :73 used `CMAKE_SOURCE_DIR`, so with `add_subdirectory(flbool)`
        the headers were not found.
  - [x] bug: :66 the installed library could not be used with `find_package`: no
        config file was installed. Now there is one, also with a version, and the
        licenses are installed too. Replaces the `export()` to the build directory.
  - [x] cleanup: :53 `FL_ENABLE_RUNTIME_ASSERTS` was also defined for users of the
        library, but only private headers use it.
  - [x] cleanup: :2-3 removed the `#V` and `#T` marks, everything is reviewed.
        :77-80 the comment described code that does not exist.
- [x] `tests/CMakeLists.txt` (24), `conformance/CMakeLists.txt` (28),
      `tools/common/CMakeLists.txt` (33), `tools/tester/CMakeLists.txt` (5)
  - [x] cleanup: `cmake_minimum_required` is only needed at the top level, and
        `CMAKE_SOURCE_DIR` is now `PROJECT_SOURCE_DIR`.
- [x] `tools/tester/src/CMakeLists.txt` (8)
  - note: nothing found.
- [x] `.clang-format` (332)
  - [x] bug: was named `.clang_format`, which clang-format does not look for.
  - [x] cleanup: 50 of the 53 C++ files did not match it. Reformatted, with
        `PointerAlignment: Right` to match the code.
- [x] `.gitignore` (3)
  - note: nothing found.
- [x] `README.md` (0)
  - [x] cleanup: was empty.
- [x] `CASES.md` (16)
  - [x] cleanup: removed, its only case is `circle-rotated-onto-itself` in
        `conformance/cases/precision.cases`.
- [x] `LICENSE` (165)
  - [x] bug: this is LGPLv3, but 25 file headers said MIT. Changed them to LGPLv3
        for now.
  - [x] bug: LGPLv3 only adds to the GPLv3, whose text was not in the repo. Added
        as `COPYING`.
