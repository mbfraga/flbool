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

## Steps

- [x] Prototype, to find out if the sweep can be shared. `take_inc_out` skips segments
      without a winding and handles equal ones as one, but here every line has to be
      looked at, also if it is on top of another one. Stop and reconsider if that makes
      the sweep for areas harder to read or slower.
- [x] Decide about lines on the outline, see below.
- [x] Join pieces. A line that crosses itself is split there, and has to be whole again.
- [x] Tests: inside and outside together have the length of the original, a line through
      a hole, through a corner, along an edge, closed figures, and one that touches the
      outline without crossing.
- [ ] Conformance cases, if the checker can be extended without much effort. It compares
      regions, so this would be a separate check. **Not done.** The checker only
      looks at which side of an outline a point is, so lines would need another checker, format
      and runner. A test compares random lines with the truth instead: every part is on the
      right side, and both sides together have the length of the original.

## Decisions

- **Lines on the outline** are inside, so that every part is in exactly one of the two
  results.
- **Closed figures in `lines`** are closed outlines. They stay closed if nothing is cut off,
  and otherwise a part can go on over the start. Only `close` closes a figure: one that ends
  where it starts stays open.
- **The area uses `m_winding_opA`**, as it is the only operand with a winding.
- **Several figures and curves keep their order and direction.** Crossings between lines leave
  no trace in the result.
- Not in the C API. That was planned before this, and nothing needs it yet.

## Results

- The loop for areas in `sweep` did not change. Lines have a small one of their own, with
  the lines as path 0. Equal segments are sorted by path, so lines on an outline come first
  and still see the windings of the outline.
- `SweepStatus::take_inc_out` was split, so that `sides_of` can be used for both.
- Dropped pieces are kept until the end. So pieces that are next to each other in the sorted
  list belong together, without comparing times or points.
- **`boolean_op` takes about 0.8% longer**, with the same results to the last bit. GCC does
  not inline the methods of `SweepStatus` anymore, as they are called from two places.
  Moving it to a header has the same effect. Not worth compiler-specific attributes.
