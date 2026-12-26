# Source tracking

Tell the caller which curve of which path every segment of the result comes from. Used to
keep styles or ids of edges, and to restore what flbool does not know about, such as
[arcs](#arcs).

## What there is

`PathCookie` already has the path, curve and time range of every edge, and stitching
keeps the curve and range of each run (`Run`). The information is only dropped when a run
becomes a `CurveCtrl`.

## API

A function of `IPathSink` that does nothing by default, called before each segment. That
does not break existing sinks, and costs nothing if it is not used:

```cpp
struct SegmentSource {
  int m_path;     ///< Index into `paths`
  int m_command;  ///< Index of the drawing command in that path
  double m_t0;    ///< Part of the curve, in the direction of the result
  double m_t1;    ///< Less than `m_t0` if the curve is reversed
};

virtual void source(const SegmentSource &) {}
```

## Steps

- [x] Keep the source next to the `CurveCtrl` in `EdgeData`, and pass it on in
      `write_to_sink`.
- [x] With more than two paths, each step only knows about the previous result. Keep the
      sources of that, and look up the original one. A part of a part of a curve is still
      a part of it, so the times only have to be scaled.
- [x] Map the curve index to a command. They are not the same: `close()` can add a line,
      and null paths are removed from the list. Count every call to the sink, including
      `move_to` and `close`, so that a caller can use it as an index into its own path. A
      closing line belongs to its `close`, or to nothing (-1) if the figure was left open.
- [x] Tests: evaluating the original curve at both times gives the ends of the segment,
      up to the tolerances, for all operators and reversed curves.
- [x] Check with `flbool_bench` that it is free if not used.

## Limits

- Where outlines almost overlap, stitching replaces pieces of both paths with one curve.
  Only that curve is reported.
- Points are rounded, so the ends are close to the original curve, not on it.

## Arcs

This is a way to get arcs back without supporting them in flbool:

1. The caller converts an arc to cubics, and remembers which commands came from it.
2. Consecutive segments of the result that come from the same arc are a part of it.
3. The caller writes one arc instead, with the original radii and rotation, between the
   ends of those segments.

flbool can not join the cubics of an arc itself, as they are different curves. The ends
are slightly off the ellipse because of rounding. SVG arcs allow that, as they are
defined by their endpoints.

- [x] Try this once in a test or example, to find out if anything is missing.

Tried in `tests/source_tracking.t.cc`: parts of a rotated ellipse come back within 0.2% of
its radius, and nothing is missing. What a caller has to know:

- The command indices and times say which segments continue each other, and the
  direction. Their total also says if it is the large arc of the two.
- A figure can start in the middle of an arc, which is then written as two.

## Results

- Every edge of `RawGraph` has its source, so nothing has to be looked up with more than
  two paths: the result of a step is an input of the next, with sources that already lead
  to the original paths.
- Null paths are skipped instead of removed, so that the index is that of the caller.
- **Not entirely free.** The results are the same to the last bit, and the benchmarks take
  0.8% longer on average. It is 2 to 3% for paths of only lines, which have the least other
  work, as every edge is 24 bytes larger. Keeping only a pointer, or reserving memory while
  stitching, made no clear difference.
