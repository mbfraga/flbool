# Stitching within a path

What is left of [better stitching](../stitching.md). Pieces of two paths
that almost overlap are joined, and slivers between them removed. If both outlines
are in the *same* path, neither happens, and results come out in many pieces.

That is on purpose: details within a path may be drawn that way, while small
differences between two paths are usually noise. `CurveFollower` is only used for
pieces of the other path, and slivers need one side from each.

It could also affect operations on more than two paths, as the previous result
becomes a single path. It hardly does, see below.

**Given up on** after measuring, at `bfed430`: it only comes up if near copies are
drawn into one path, and I only have made-up examples of that. Joining would fix
those, if they turn up.

## Steps

- [x] Measure it: the shapes from `tests/stitching.t.cc`, with both in one path.
- [x] Find out if it comes up in practice, for example with three or more paths.
      Stop here if not. It does not, so the rest was only tried as a prototype.
- [ ] Try joining pieces of different figures of a path. Within a figure, keep it
      as it is.
- [ ] Decide about slivers separately. Joining only moves outlines, but removing
      slivers loses regions.

## Measurements

Average number of segments of a union, for the shapes from `tests/stitching.t.cc` in
4 positions each. "Joined" is a prototype that treats every figure as a path of its
own when joining. The single path was combined with a triangle far away, which is
not counted.

| Second shape                  | Two paths | One path | One path, joined |
|-------------------------------|----------:|---------:|-----------------:|
| Same, or split at t=0.5       |       3.8 |      3.8 |              3.8 |
| Split at t=0.3                |       3.8 |     34.5 |              3.8 |
| Moved by 0.001                |       3.8 |      9.8 |              3.8 |
| Moved by 0.01                 |       3.8 |     41.4 |              3.8 |
| Moved by 0.05                 |       6.2 |      9.9 |              6.2 |
| Rotated by 1 degree (circle)  |       4.0 |     47.0 |              4.0 |
| Rotated by 30 degrees (circle)|       6.8 |     29.5 |              6.8 |

With an even-odd winding, one path also keeps up to 87 figures of slivers.

Several paths, one after the other, averages of 16 random cases. "Joined" here even
joins different curves of the same figure, as figures of a previous result often
touch, so it is about the most that joining could help:

| Paths                                              | Now   | Joined |
|----------------------------------------------------|------:|-------:|
| Union of 10 circles that are almost equal          |   6.4 |    6.6 |
| Intersection of the same                           |   6.0 |    6.0 |
| Xor of 3 of them                                   |  35.4 |   32.7 |
| Xor of 10 of them                                  | 275.9 |  206.6 |
| Circle cut by 4 others, union of its pieces        |  12.6 |   13.1 |
| Same, with every piece moved by up to 0.02         |  49.8 |   49.5 |

- The xors and moved pieces are not good, but not because of this. I did not look for the
  cause. One candidate is in [better stitching](../stitching.md): slivers are kept if
  the outlines touch without crossing, or never touch.
- Also removing slivers between figures of a path helps if moved pieces are all in
  one path (135 to 46 segments, with joining), but not for the rows above.

## Risks

- Losing thin shapes that someone drew. The tests for thin shapes, rims and dropped
  loops have to keep passing, and need versions with everything in one path.
