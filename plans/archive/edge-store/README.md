# Edge store

The three TODOs in `src/fl_edge_store.h` and `src/fl_edge_store.cc`. None changes
results, so each had to make the code simpler or faster to be worth it.

- [x] "Do we ever need more than two?": no, only path ids 0 and 1 are used. The
      curves are in an array of two, without the resize.
- [x] Level 1 has to be mutable: only for the interval of a flattened quad. Those are
      in a vector next to it now. The store itself stays mutable, as flattening also
      adds pixels, level 2 segments and time ranges.
- [x] Nested vectors: all time ranges are in one vector, and a cookie has a single
      index to it instead of two. `CurveStore`, `PathStore`, `L0TimeRange` and
      `IndexPair` are gone, as only the curve itself was left in them.

`lines_at` replaces looking up the interval and then every segment in it.

## Results

- The same output, bit for bit, for 1500 random inputs with every operator, with and
  without stitching and removing slivers.
- 1 to 3% faster in total, in 11 benchmarks. Splitting takes 2 to 57% less time, most
  for polygons, as every line had a vector of its own. Stitching takes 3 to 10% less.
  The machine was busy, so these are the best of 6 runs, alternating between both.
