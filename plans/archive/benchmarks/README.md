# Benchmarks

There were five benchmarks, all unions of two or three circles, skipped by default
and without a baseline to compare with. They are now a separate program,
`flbool_bench`, see `tests/bench.cc` and "Testing" in the main README.

## Steps

- [x] Base: polygons, quads and cubics, each with few and with many points, and both
      far apart and overlapping.
- [x] Other operators than union, and more than two paths.
- [x] Interesting ones: glyphs, a comb with many crossings, many small shapes in a
      large one, and outlines that almost overlap.
- [x] Time the steps separately: intersections, creating the queue, sweep, slivers
      and stitching. `boolean_op` was split for this. The program repeats its steps,
      and checks that the result is the same.
- [x] A command that saves the results, and one that compares with them. Times
      depend on the machine, so do not commit them as limits.
- [x] Two benchmarks had the same name ("three overlapping circles"), and one also
      wrote a PNG. Both are gone.

## Notes

- The program does its own timing, as nanobench can not time parts of a call. So
  nanobench is no longer a dependency.
- glibc may return memory to the system after each call, which makes timing repeated
  ones misleading. The program turns that off.
- A test runs every benchmark once, so that they keep working. It checks no times.
- Comparing two runs of the same build gave differences of about 1%, and 3% for the
  largest case. Changes that are probably not noise are marked with a `*`.

## Results

- Finding intersections and creating the queue take 50 to 75% of the time of most
  cases. Slivers usually take less than 5%.
- `create_intersections` compares each segment with all active ones, and its own
  comment calls that very inefficient. It matters with many shapes: from 100 to 2500
  small ones in a large one, the total takes 33 times as long, and finding
  intersections about 45 times. It is then 47% of the total, instead of 35%.
- In the comb, a third of the time is writing the result, which includes finding
  the paths in the graph. In most other cases it is about 5%.
