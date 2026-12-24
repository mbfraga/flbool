# Benchmarks

`tests/boolean_ops_bench.t.cc` has five benchmarks. All are unions of two or three
circles, they are skipped by default, and there is no baseline to compare with.

## Steps

- [ ] Base: polygons, quads and cubics, each with few and with many points, and both
      far apart and overlapping.
- [ ] Other operators than union, and more than two paths.
- [ ] Interesting ones: glyphs, a comb with many crossings, many small shapes in a
      large one, and outlines that almost overlap.
- [ ] Time the steps separately: intersections, creating the queue, sweep, slivers
      and stitching.
- [ ] A command that saves the results, and one that compares with them. Times
      depend on the machine, so do not commit them as limits.
- [ ] Two benchmarks have the same name ("three overlapping circles"), and one also
      writes a PNG. Fix both.

## Notes

- Timing repeated calls can mislead, as glibc may return memory to the system after
  each one. See the note on this file in [the file review](../archive/file-review.md).
- `create_intersections` compares each segment with all active ones, and its own
  comment calls that very inefficient. Paths with many points would show if it matters.
