# Stitching within a path

What is left of [better stitching](../archive/stitching.md). Pieces of two paths
that almost overlap are joined, and slivers between them removed. If both outlines
are in the *same* path, neither happens, and results come out in many pieces.

That is on purpose: details within a path may be drawn that way, while small
differences between two paths are usually noise. `CurveFollower` is only used for
pieces of the other path, and slivers need one side from each.

It also affects operations on more than two paths, as the previous result becomes a
single path.

## Steps

- [ ] Measure it: the shapes from `tests/stitching.t.cc`, with both in one path.
- [ ] Find out if it comes up in practice, for example with three or more paths.
      Stop here if not.
- [ ] Try joining pieces of different figures of a path. Within a figure, keep it
      as it is.
- [ ] Decide about slivers separately. Joining only moves outlines, but removing
      slivers loses regions.

## Risks

- Losing thin shapes that someone drew. The tests for thin shapes, rims and dropped
  loops have to keep passing, and need versions with everything in one path.
