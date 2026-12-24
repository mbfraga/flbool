# Better stitching

Where two outlines almost overlap, results come out in many pieces. Measured at
`e132f6b` with default options, on a circle of radius 80 and a second one:

| Second circle              | Union | Intersection | Xor                    |
|----------------------------|------:|-------------:|------------------------|
| Same, mirrored or reversed |     4 |            4 | empty                  |
| Each curve split at t=0.5  |     4 |            4 | empty                  |
| Each curve split at t=0.3  |    76 |          108 | 288 in 116 figures     |
| Rotated by 1 degree        |    76 |           68 | 168 in 76 figures      |
| Rotated by 30 degrees      |    56 |           56 | 176 in 80 figures      |
| Moved by 0.0001            |     4 |            4 | empty                  |
| Moved by 0.001             |    24 |           24 | 44 in 21 figures       |
| Moved by 0.01              |   114 |          114 | 424 in 206 figures     |

Numbers are segments. 4 to 8 would be right for the first two columns.

**Now** (steps 1 to 3 are done) the first two columns are 4, except for a union of
8 if rotated by 30 degrees. The last column is empty for every row.

These numbers are noisy, as they depend on how coordinates round. The conformance
case `circle-rotated-onto-itself` is also a rotation by 30 degrees, with input
rounded to 10 digits, and has 152 for the union. Its variants have 112 to 156.

## Why

- The outlines cross each other many times, by about a pixel (0.01) of the snap
  rounding grid. The result follows whichever is outside, so it keeps switching.
- `areContiguous` only joins pieces of curves with equal control points. A curve
  and a part of it are the same geometry, but count as different.
- Splitting at t=0.3 shows that the curves do not need to differ. Each is turned
  into quads on its own, and the two approximations cross.
- Tolerances only move the problem. None of the 12 combinations of simplify
  (0.0001 to 0.1) and snap rounding (0.001 to 0.1) that I tried fixes every case.

There are two problems, which need different fixes:

1. **Too many pieces** along one outline: union and intersection.
2. **Slivers** between the outlines: xor and differences. Pieces can not be joined
   there, as a node where slivers meet has several edges and has to stay.

## Approach

Join pieces if *one original curve* passes close to all of them, instead of only if
they come from equal curves. An estimate on the current output, joining the
longest runs that stay within a distance of a single original curve:

| Second circle, union / intersection | Now       | 0.01 (1 px) | 0.02 (2 px) | 0.04 (4 px) |
|-------------------------------------|----------:|------------:|------------:|------------:|
| Split at t=0.3                      |  76 / 108 |       4 / 8 |       4 / 4 |       4 / 4 |
| Rotated by 1 degree                 |   76 / 68 |     36 / 12 |       4 / 4 |       4 / 4 |
| Rotated by 30 degrees               |   56 / 56 |     16 / 24 |      16 / 4 |       8 / 4 |
| Moved by 0.01                       | 114 / 114 |     12 / 12 |       4 / 4 |       4 / 4 |
| Moved by 0.05                       |   22 / 22 |       6 / 6 |       6 / 4 |       6 / 4 |

So 2 to 4 pixels are enough here, and `kMaxStitchGapPixels` already allows 4. This
is only an estimate: it samples points, tries every start, and ignores nodes that
have to stay.

## Steps

Each is useful by itself and can be a separate commit.

### 1. Tests first

- [x] `tests/stitching.t.cc`: upper limits for the number of segments and slivers,
      for a circle, cubics, quads and a polygon in several positions. They are well
      above the current counts, as those are noisy. Lower them with every step.
- [x] Things that must *not* change: loops that were dropped, thin shapes, rims
      wider than the tolerance, and the outline itself compared to
      `m_stitch = false`. Joining without looking at times makes two of these fail.
  - note: joining moves outlines by less than 0.01 now, and may by 0.05.
  - note: polygons are fine already, unless moved by a pixel or more. Lines have
    no approximations that cross.
- [x] Conformance cases `circle-split` and `circle-moved-slightly`. The first is
      messy, just like `circle-rotated-onto-itself`.
- [x] Time of the benchmarks, in microseconds per union (pixel size 1). To compare
      with, run them on the same machine: `test_flbool -ns -tc='*two*'`

      | Two circles of radius 300 | Before | Step 2 | Step 3 |
      |---------------------------|-------:|-------:|-------:|
      | Equal                     |    165 |    180 |    181 |
      | Almost equal (new)        |    208 |    246 |    250 |
      | Partially overlapping     |     37 |     39 |     40 |

### 2. Join pieces along one original curve

In `stitchAll`, only through nodes with one edge in and one out, as now.

- [x] Find where a piece lies on another curve: `CurveFollower`. It compares the
      control points of the piece with those of the same part of the curve, which
      limits the distance everywhere in between.
- [x] Extend a run while some original curve stays within the tolerance. Only try
      the curves that the run itself comes from.
- [x] Always compare with the original curve, never with the previous piece, or
      errors add up along the run.
- [x] Times have to move forward, without jumps larger than the gap allowed now.
      This keeps dropped loops from coming back.
- [x] Directions have to match too, or a hairpin could be joined to itself.
- [x] Pieces of the same curve only compare times, as before, so results without
      overlaps do not change.
- [x] The tolerance is at most 1/16 of the size of the curve. Without that, shapes
      of a few pixels lose regions.
- note: only pieces of the *other* path are joined by distance, as details within
  a path may be drawn on purpose. So two outlines that almost overlap within one
  path still come out in many pieces.

Done: union and intersection have 4 to 8 segments for every row of the first
table, and all existing tests and conformance cases still pass.

### 3. Remove slivers

- [x] Before joining, find loops of two chains between the same two nodes, one
      from each operand, that are closer than the tolerance everywhere.
- [x] Remove both chains. Every node keeps as many edges in as out, so figures stay
      closed. Nodes that are left with one of each can then be joined by step 2.
- [x] Never remove a loop that comes from a single operand: that is a thin shape
      someone drew.

- [x] The width is also at most 1/16 of the size of the figures that a sliver comes
      from. Without that, small shapes disappear, even from a union.
- [x] A union only loses gaps, never regions. Otherwise the union of two thin strips
      could be a sliver as a whole, as their size says nothing about their width.
- [x] `m_remove_slivers` turns this off.
- [x] The conformance runner scaled `m_flatten_tolerance`, which is relative to the
      snap rounding already. For cases scaled by 1000 it was 10 pixels instead of
      0.1, so edges were too far from straight to compare them.
- note: a sliver is only found if it has one side from each path. If the outlines
  also touch without crossing, the sides alternate more often, and it is kept.
  Seen once, for the xor of a polygon and one moved by a pixel.
- note: a rim between outlines that never touch is kept, however thin it is.

Done: `circle-rotated-onto-itself` is no longer messy, `--strict` passes, and every
xor of the first table is empty.

### 4. Only if needed: agree on shared curves before the sweep

Recognise that a curve is a part of another one, and turn both into the same
quads. Then the outlines are equal, and there is nothing to repair afterwards.

Not needed so far: repairing takes at most 20% of the time in the benchmarks, and
no artifacts showed up in 26,000 random pairs.

Not first, as it only helps with exact parts of a curve. Rotated and moved shapes
still need steps 2 and 3, which also handle exact parts according to the estimate.
Worth it if repairing turns out slow, or leaves artifacts.

## Risks

- **Joined curves move by up to the tolerance.** They could cross a nearby edge
  that they did not cross before. Compare with `m_stitch = false` on random
  shapes: the area difference has to stay within tolerance x length.
- **Shapes of a few pixels**, where the tolerance is not small. This already caused
  lost regions once, see `715c779`.
- **Nodes stay on the grid**, so curves and nodes may not match exactly. Already
  the case today, but longer runs make it easier to notice.
- **Time**: finding the closest point is slow compared to the current check.

## Decided

- [x] Tolerance for joining: start with 4 pixels, the same as for gaps. Go down to 2
      if the random tests show regressions.
- [x] A difference may lose a real rim thinner than the tolerance (0.04 units by
      default), with an option next to `m_stitch` to turn that off.
