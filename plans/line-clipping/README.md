# Clipping open paths

Cut lines and curves with a shape, and keep what is inside or outside of it. For example
hatching, roads on a map, or a stroke that ends at an outline.

## Open figures stay closed in `boolean_op`

Boolean operations are about areas, and an open figure only has an area once it is closed.
Filling does the same in SVG and in most graphics libraries. So implicitly closing figures
is not a workaround for the conformance cases: those describe what is expected, and
neither they nor `boolean_op` have to change.

A path that is clipped as a line is **another kind of operand**. So it gets its own
function, instead of a guess based on a missing `close()`, which would turn a forgotten
one into a different result.

## API

```cpp
enum struct ClipSide { Inside, Outside };

/// Writes the parts of `lines` that are inside or outside of `area`
BooleanStatus clip_lines(const IPathSource &lines, const IPathSource &area,
                         ClipSide side, BooleanOptions opts, IPathSink *result);
```

One area is enough. Several can be combined with `boolean_op` first.

## How

Splitting and rounding are the same as now, but the rest is simpler than for areas:

1. Read `lines` without closing its figures. `GraphBuilder` needs an option for that.
2. Create the queue as usual, with the lines as another path that has no winding.
3. In the sweep, keep each piece of a line if the region around it is inside, or outside.
4. Sort the pieces by curve and time, and join those that follow each other. Cookies have
   all of that. There is no graph to traverse, and direction and order are kept.

## Design notes

Worked out but not implemented or tried yet:

- Lines are path 0 and the area is path 1. Equal segments are sorted by key, so lines then
  come before edges of the area, and still see their windings. The windings of lines are
  summed separately and can be ignored.
- `SweepStatus` only needs a function for the windings on both sides of a segment, split
  off from `take_inc_out`. Clipping can have its own small loop over the queue, so the one
  for areas does not change. A piece is inside if either side is.
- Collect all pieces, also those that are dropped, and sort them by curve and time. Kept
  pieces that are next to each other then belong together, without comparing times.
- `GraphBuilder` without closing: only `close` leads back to the start node, with a line
  of no length if it is there already. So a figure is closed if its last edge ends at the
  node where the first one starts.
- Write the result as a `RawGraph` with separate nodes for each figure, which
  `PathGraph::write_to_sink` keeps in order.
- Use `m_winding_opA` for the area, as it is the only operand with a winding.

## Steps

- [ ] Prototype, to find out if the sweep can be shared. `take_inc_out` skips segments
      without a winding and handles equal ones as one, but here every line has to be
      looked at, also if it is on top of another one. Stop and reconsider if that makes
      the sweep for areas harder to read or slower.
- [ ] Decide about lines on the outline, see below.
- [ ] Join pieces. A line that crosses itself is split there, and has to be whole again.
- [ ] Tests: inside and outside together have the length of the original, a line through
      a hole, through a corner, along an edge, closed figures, and one that touches the
      outline without crossing.
- [ ] Conformance cases, if the checker can be extended without much effort. It compares
      regions, so this would be a separate check.

## To decide

- **Lines on the outline**: count them as inside, so that every part is in exactly one of
  the two results.
- **Closed figures in `lines`**: they are outlines, so the closing line is clipped as
  well. If the start is kept, join the last piece with the first.
