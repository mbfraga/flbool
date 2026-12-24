# Test coverage

Measured at `59c70e9` with gcov: the unit tests run 91 to 100% of the lines of the
larger files in `src/`, and most of what is left are failed asserts. So this is about
what is *checked*, not about reaching a percentage.

## Unit tests

- [ ] `tests/simple_boolean_ops.t.cc` and `tests/edge_store.t.cc` only write PNGs.
      Add checks, or move them to `tools/tester`.
- [ ] No unit test uses `WindingOperator::EvenOdd`, only conformance cases do.
      Add it to the random tests.
- [ ] Remove or restore the commented-out tests in `simple_boolean_ops.t.cc` and
      `snap_round_pixels.t.cc`.
- [ ] `SweepStatus::find` has a fallback for when the order is inconsistent, which
      never runs. Find an input that needs it, or replace it with an assert.

## Conformance cases

- [ ] Outlines that almost overlap within one path, see
      [stitching within a path](../stitching-within-a-path/README.md).
- [ ] Quads that almost overlap. The current cases of this kind are circles, made
      of cubics.
- [ ] Every bug fixed from now on, if it can be written as a case.

## Measuring

Build with `-DCMAKE_BUILD_TYPE=Debug -DCMAKE_CXX_FLAGS=--coverage`, run `ctest`, and
then `gcov`. Conformance operations run in their own processes, and do not seem to
be counted: `EvenOdd` shows up as never used, although cases use it.
