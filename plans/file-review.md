# File review

Going through every tracked file together, one at a time, looking for bugs and
cleanup. Listed so that a file mostly comes after the ones it depends on.

- Check a file once we have reviewed it and its findings are fixed or written down.
- Put findings under the file as nested checkboxes: `- [ ] bug: ...` or
  `- [ ] cleanup: ...`, with a line number.
- **V** means `src/CMakeLists.txt` already marks the file as validated (`#V`).
  Some of those have had bug fixes since, so they are still listed.
- Line counts are from `0cd6db4`. Known bugs are in `boolean-op-bugs.md`.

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
  - [ ] decide: `FL_ENABLE_RUNTIME_ASSERTS` is ON by default, so a failed assert
        in a release build kills the program using the library.
        Still ON; suggested turning it off before a release.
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
  - note: neither affects results today. The only caller, `calculateMatch` in
    `fl_path_graph_cookie_util.cc`, is only used in commented-out code.
  - [x] cleanup: :56 says two Newton steps, the code does 3. :230 says t=0, the
        code uses `startT`. :239 compares int with size_t.
- [ ] `src/fl_curve_base_types.h` (133) **V**
- [ ] `src/fl_curve.h` (205) **V**
- [ ] `src/fl_line_or_mono_quad.h` (74) **V**
- [ ] `src/fl_intersect_util.h` (139) **V**
  - [ ] cleanup: :67, :103 functions defined in a header without `inline`. Links
        only because one file includes it.
  - [ ] check: :34, :49 `epsilon_equals` on areas, so very short segments may be
        treated as parallel.
- [ ] `src/fl_path_flatten.h` (87) **V**
- [ ] `src/fl_path_simplify.h` (134) **V**
  - [ ] cleanup: :72 `step_vector` is never used, and its last sign looks wrong
        (`- v1`, `Bezier3::derivative_coefficients` has `+ v1`). Remove it.

## 3. Public API

- [ ] `include/flbool/fl_base_types.h` (67) **V**
- [ ] `include/flbool/fl_path_source.h` (39) **V**
- [ ] `include/flbool/fl_boolean_op.h` (147) **V**

## 4. Path graph

- [ ] `src/fl_path_graph_storage.h` (215)
- [ ] `src/fl_path_graph_storage.cc` (124)
- [ ] `src/fl_path_graph.h` (95)
- [ ] `src/fl_path_graph.cc` (699)

## 5. Edge store and snap rounding

- [ ] `src/fl_snap_round_pixels.h` (82) **V**
- [ ] `src/fl_edge_store.h` (171) **V**
- [ ] `src/fl_edge_store.cc` (350) **V**
- [ ] `src/fl_edge_sweep_event.h` (205): TODO doubts its epsilon compare
- [ ] `src/fl_stable_snap_round.h` (69) **V**
- [ ] `src/fl_stable_snap_round.cc` (775) **V**: disabled Bentley-Ottmann sweep

## 6. Boolean op

- [ ] `src/fl_path_graph_cookie_util.h` (25)
- [ ] `src/fl_path_graph_cookie_util.cc` (645): commented-out partial-match stitching
  - [ ] bug?: :450 `FL_ASSERT(true)` never fires, probably meant `false`. Check
        whether the branch is reachable first.
- [ ] `src/fl_boolean_op_priv.h` (17)
- [ ] `src/fl_boolean_op.cc` (316)

## 7. Tests

- [ ] `tests/main.cc` (2)
- [ ] `tests/snap_round_pixels.t.cc` (212)
- [ ] `tests/edge_sweep_event.t.cc` (11)
- [ ] `tests/edge_store.t.cc` (68): only writes PNGs, no assertions
- [ ] `tests/path_graph.t.cc` (117)
- [ ] `tests/simple_boolean_ops.t.cc` (130): only writes PNGs, no assertions
- [ ] `tests/boolean_op_winding.t.cc` (441)
- [ ] `tests/boolean_ops_bench.t.cc` (111)

## 8. Test tools

- [ ] `tools/common/include/testutil_path_traverser.h` (61)
- [ ] `tools/common/src/testutil_path_traverser.cc` (189)
- [ ] `tools/common/include/testutil_path_graph_utils.h` (28)
- [ ] `tools/common/src/testutil_path_graph_utils.cc` (172)
- [ ] `tools/common/include/testutil_image_context.h` (60)
- [ ] `tools/common/src/testutil_image_context.cc` (152)
- [ ] `tools/common/include/testutil_svg_parser.h` (17)
- [ ] `tools/common/src/testutil_svg_parser.cc` (418)
- [ ] `tools/tester/src/main.cc` (185)

## 9. Conformance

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
- [ ] `conformance/cases/touching.cases` (106)

## 10. Build, config and docs

- [ ] `CMakeLists.txt` (78)
- [ ] `cmake/FetchDependencies.cmake` (44)
- [ ] `src/CMakeLists.txt` (97)
- [ ] `tests/CMakeLists.txt` (24)
- [ ] `conformance/CMakeLists.txt` (28)
- [ ] `tools/common/CMakeLists.txt` (33)
- [ ] `tools/tester/CMakeLists.txt` (5)
- [ ] `tools/tester/src/CMakeLists.txt` (8)
- [ ] `.clang-format` (332)
  - [x] bug: was named `.clang_format`, which clang-format does not look for.
  - [ ] cleanup: 50 of the 53 C++ files do not match it. Reformat later:
        doing it now would clash with other agents' work.
- [ ] `.gitignore` (2)
- [ ] `README.md` (0): empty
- [ ] `CASES.md` (16)
- [ ] `LICENSE` (165)
  - [x] bug: this is LGPLv3, but 25 file headers said MIT. Changed them to LGPLv3
        for now.
- [ ] `plans/boolean-op-bugs.md` (118)
