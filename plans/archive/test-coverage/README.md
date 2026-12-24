# Test coverage

Measured at `59c70e9` with gcov: the unit tests run 91 to 100% of the lines of the
larger files in `src/`, and most of what is left are failed asserts. So this is about
what is *checked*, not about reaching a percentage.

## Unit tests

- [x] `tests/simple_boolean_ops.t.cc` and `tests/edge_store.t.cc` only wrote PNGs.
      They have checks now, and the color test moved to `tools/tester`.
- [x] No unit test used `WindingOperator::EvenOdd`. Random tests now use all
      winding operators.
- [x] Remove or restore the commented-out tests in `simple_boolean_ops.t.cc`
      (restored) and `snap_round_pixels.t.cc` (removed, it was a benchmark that used
      code that no longer exists).
- [x] `SweepStatus::find` has a fallback for when the order is inconsistent, which
      never ran. It is needed, and has a test now, see below.

## Conformance cases

- [x] Outlines that almost overlap within one path, see
      [stitching within a path](../../stitching-within-a-path/README.md).
- [x] Quads that almost overlap. The other cases of this kind are circles, made of
      cubics.
- [x] Every bug fixed from now on, if it can be written as a case. This is a rule and
      not a task, so it moved to the [conformance README](../../../conformance/README.md).

## The fallback of `SweepStatus::find`

Found by fuzzing polygons with points that are almost on a line, on a grid of 1.
Results were right in both of these cases:

- From coordinates of about 1e9 pixels, cross products are too large for a double.
- Once in about 800,000 runs with coordinates of about 1e4, two *rounded* segments
  still crossed each other by less than a pixel. So snap rounding does not remove
  every crossing. Not looked into any further.

## Measuring

Build with `-DCMAKE_BUILD_TYPE=Debug -DCMAKE_CXX_FLAGS=--coverage`, run `ctest`, and
then `gcov`. Conformance operations are not counted: they run in their own processes,
which end with `_exit`, and that skips writing the counters.
