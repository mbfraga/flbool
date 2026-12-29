# Later

Ideas that are fine, but not worth it now. Give one its own plan before starting on it.

## Holes and nesting

Which figures are holes, and which outline they belong to. For fonts, CAD, maps and
triangulation, but not needed for drawing.

**Holes are already known.** Every edge of a result has the inside on the same side, so
the signed area of an outline is positive and that of a hole negative. Four nested squares
with an even-odd fill have areas of 10000, -6400, 3600 and -1600. This is not documented.

- [ ] Small enough to do any time: check it with random paths, including figures that
      touch at a point, and then document it in `fl_boolean_op.h`.

**Which outline a hole belongs to** is the part that adds complexity. The sweep knows what
is next to an edge, but slivers and stitching change edges after that. Searching
afterwards has to handle holes that touch their outline, and would be quadratic without an
index. The API also needs a way to return a tree, instead of only a sink. Callers can do
the search themselves until someone needs this.

## Divide

Returns every piece of two overlapping paths, instead of one combination. For two circles:
the left crescent, the lens in the middle, and the right crescent. Editors use it to cut
shapes along each other and then move or color the pieces.

The same is possible now with three operations: `AWithoutB`, `Intersection` and
`BWithoutA`. A function for it would only have to sweep three times, and could share the
steps before that, which take most of the time. With more than two paths, the number of
combinations grows quickly, so it would be only for two.

## Where outlines cross

What is left of [queries](../archive/queries/README.md).

- [ ] First find out what is needed: only points, or also the curves and times? The
      magnets of the snap rounding are not the answer as they are. They include crossings
      within a path, are rounded, and are found on flattened curves.
- [ ] Only do this with a real use for it. Precise times need a step that refines them on
      the original curves.

## Path type and SVG

A simple path that implements `IPathSource` and `IPathSink`, and maybe reads and writes
SVG path data, so that trying the library needs less code. There are three of them in the
tests, conformance runner and tools already. The arrays of the [C API](../archive/c-api/README.md)
may turn out to be enough.

## One sweep

Sweep over all paths at once, instead of combining them one by one. This is another way to
do step 6 of [performance](../archive/performance/README.md#6-many-paths), which stays deferred.

It is not the same as merging the other paths into one operand. That gives wrong results:
with a non-zero winding, figures in opposite directions cancel out. Here, every path keeps
its own winding number, and the operator is applied to them in order.

Prototyped at `860c4da`, with about as much code as before. A union of 100 random circles
takes 4 ms instead of 51. In 750 random operations on 3 to 6 paths, with shared edges,
almost equal outlines, opposite directions and even-odd fills, both ways had every tested
point on the right side.

**But it leaves many more slivers where outlines almost overlap**, except for unions and
intersections. Total figures of 30 cases each:

| Circles that are almost equal | One by one | One sweep |
|-------------------------------|-----------:|----------:|
| Union        |  30 |  30 |
| Intersection |  30 |  30 |
| Exclusion    |  69 | 689 |
| `AWithoutB`  |  39 |  91 |
| `BWithoutA`  |  17 | 228 |

Probably because a sliver is only found if each of its sides comes from a single path. One
by one, slivers are removed after every step, and the previous result counts as one path.

- [ ] Only with a real use for many paths. Slivers between three or more paths have to be
      solved first. Using it only for unions and intersections avoids that, but keeps both
      ways in the code.

## Small ideas for curves

What is left of [small curves](../archive/small-curves/README.md).

- [ ] Add enlarged cases to the conformance runner, with tolerances that are not scaled.
      The runner scales them along with a case, so it never flattens finely.
- [ ] Sort indices in the queue instead of whole events, if there are fewer than 1024. Only
      for WebAssembly, where copying them is slow, and not measured there. Natively it is
      0.4% faster on average, from +1% to -2%. Sorting the packed points that large queues
      use is up to 3% slower for small shapes.
- [ ] Decide on the simpler `lerp`, `a + t * (b - a)`. It saves 4 to 18%, but changes the
      last bits of results.
