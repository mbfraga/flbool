# Conics

Circles made of cubics are not exact, so a circle that is rotated is only almost the same.
As conics they would be equal, and equal curves are fast since they are
[shared](../small-curves/README.md#sharing-equal-curves).

**Implemented in another way** after this was written, see [conics](../../conics/README.md).
Kept for context, as it was when it was **not planned**. See [why](#why-it-is-not-planned). The rest is the
plan as it was before that, except for corrections that are marked.

Written after `c31eb2c`, with shared curves. Nothing of it is implemented. Numbers are
measured unless they are marked as an assumption.

## Why it is not planned

- **The gain is narrow.** It is mostly for the same circle at two different rotations.
  Circles that start at the same angle already take 3.8 µs, and small shifts would not get
  faster.
- **The cost is not.** About 20 files, the C API and its ABI, both bindings, and a new way to
  compare curves for stitching, which is unsolved.
- **No caller is known** that needs it. Exact conics in results would be a better reason than
  speed, if somebody asks for them.
- **Comparing shapes first**, step 1, was tried as well and is not merged. It helps less than
  expected.

### Step 1, measured

Union of a circle with itself, rotated by every whole degree from 1° to 89°, at `2d2c29d`:

| Radius | Median before | Median after | Angles that take less than 30 µs |
|-------:|--------------:|-------------:|---------------------------------:|
| 2   |  44 µs |  20 µs | 89 of 89 |
| 3   |  60 µs |  20 µs | 89 of 89 |
| 5   |  91 µs |  21 µs | 57 of 89 |
| 10  | 135 µs | 125 µs | 33 of 89 |
| 18  | 180 µs | 171 µs | 23 of 89 |
| 30  | 206 µs | 194 µs | 15 of 89 |
| 100 | 274 µs | 275 µs |  2 of 89 |
| 300 | 387 µs | 392 µs |  0 of 89 |

- 1°, 30° and 45°, which are used below, are not typical. For small circles, the limit is
  probably `kMaxVertexDistance`. A larger one was not tried here, as it can move curves that
  are only close to each other.
- **No map of times is necessary** if shapes are only compared for curves of the second path.
  Of equal edges, the sweep uses the first one, so nothing reads the times of the others.
  Only `clip_lines` needs those of the first path.
- Comparing 16 places in both directions also finds curves that go back over themselves.
- That was 47 new lines and 22 removed. All benchmarks had the same bits, but most of those
  with circles took 1 to 2% longer. 1500 random rotated circles and ellipses were right, and
  the conformance runs had the same outcome with 8 seeds. The test that curves are the same
  up to half a pixel would have to change, as it moves a control point and not the shape.

## Summary

- **Compare the shape of cubics first**, instead of their control points. It is a small
  change, and helps callers with cubics. Corrected: it only covers rotated circles at any
  angle up to a radius of about 3 with the default grid, not 18.
- Conics are worth it for larger circles, for exact results, and for callers that have
  conics already, like Skia. Not for small shifts, which stay as slow as they are.
- If so, support **conics**, not only circular arcs. They cost about the same inside, and
  ellipses are as common.
- Keep them as three points with three weights inside. Then time stays linear when they are
  split, which most of the code relies on. Only the API has a single weight.
- Results only have conics if the caller asks for that. Otherwise they are written as
  cubics.
- With this, the same arcs are equal in the way that shared curves need: no search for
  equal circles is necessary.

## Why

Union of a circle with itself, rotated. Natively, in µs, on a Ryzen 9950X3D:

| Radius, angle | flbool, cubics | Skia, cubics | Skia, conics |
|---------------|---------------:|-------------:|-------------:|
| 100, 1°  | 220 | 201 | 39 |
| 100, 30° | 184 | 170 | 36 |
| 100, 45° | 249 | 209 | 32 |
| 300, 1°  | 358 | 188 | 39 |
| 300, 30° | 236 | 179 | 36 |
| 300, 45° | 301 | 299 | 32 |

Equal circles take 3.8 µs in flbool. With every curve divided at another point, which is
closest to what conics would give, it is 5.8 µs.

A quarter arc as a cubic is up to 0.027% of the radius too far out, at two places that move
with the rotation. How far two rotated circles are apart, in pixels of the default grid
(0.01):

| Angle | Radius 10 | Radius 100 | Radius 300 |
|-------|----------:|-----------:|-----------:|
| 1°    | 0.02 | 0.2 | 0.7 |
| 30°   | 0.26 | 2.6 | 7.9 |
| 45°   | 0.09 | 0.9 | 2.6 |

Up to half a pixel, sharing them would be fine. The control points are 2 to 750 pixels apart
though, as the same point is at another time.

### What the notes say

[Background](../../../docs/background.md#result) says that there is not much benefit in arcs
once shapes are clipped, and the header tells callers to convert them.
[Source tracking](../source-tracking/README.md#arcs) can restore them.

- That still holds for the outline of a result. An error of 0.03% is not visible, and
  callers can restore arcs.
- It does not hold for speed. The error is larger than the grid for circles of common sizes,
  and that makes the same circle 50 to 90 times as slow as an equal one.
- Restoring arcs does not help with that. It happens after the operation.

## First: compare shapes instead of control points

Tried in a copy: 17 points of a part are compared with the closest points of the other one.
In µs:

| Radius, angle | Control points | Shape | Shape, and vertices up to 0.5 pixels away |
|---------------|---------------:|------:|------:|
| 10, 1°   |  74 |  14 |  14 |
| 10, 30°  | 120 | 121 |  14 |
| 10, 45°  |  94 |  16 |  16 |
| 100, 1°  | 220 |  14 |  14 |
| 100, 30° | 184 | 183 | 184 |
| 100, 45° | 249 | 256 | 257 |
| 300, any | 236–358 | the same | the same |

- A vertex has to be on the other curve for both to be split there. The limit for that is
  0.1 pixels, and radius 10 at 30° is 0.17 off. A larger limit moves curves that are only
  close to each other, see `kMaxVertexDistance`, so that needs its own test runs.
- `CurvePart::to_twin` maps times linearly. With another parametrization, the times of
  `clip_lines` would be off by up to the distances above. It has to look for the closest
  time instead.
- It does not check yet if a curve goes back over itself between the 17 points.

**It should come first**: it is one function and its tests, needs no new API, and decides
how much is left for conics. It does not help further apart than half a pixel, so neither
with large circles nor with small shifts (0.01 units is one pixel already).

**Going further than half a pixel** is another problem. Slivers of up to 4 pixels are
removed, so treating curves as equal up to that distance sounds possible. But their ends
round to different pixels, so vertices would have to move, and what is next to them as well.
That changes results. Not tried, and not part of this plan.

## Which curves

| Caller | Has | Needs |
|--------|-----|-------|
| SVG        | Elliptical arcs, rotated, up to 360° | Arcs back, or cubics |
| Skia       | `conicTo` with one weight; circles, ovals and rounded rectangles are conics | Conics back |
| Blend2D    | `conic_to` with one weight, and arcs | Either |
| Fonts, PDF | Quads or cubics | Nothing |

- **Only circular arcs** would be enough for circles and rounded rectangles. But every
  scaling that is not uniform makes ellipses, and sources are meant to transform their
  points. That works for conics, as the weight does not change.
- **Conics** include ellipses, and also parabolas and hyperbolas, which come for free.
- An arc of an ellipse is a conic with the tangents crossing in the control point, and the
  cosine of half its angle as weight. At 180° there is no such point, so converting SVG arcs
  splits them, best at 90°. That belongs into a helper, not into the core.

## API

- **`IPathSink`**: `conic_to(cx, cy, x, y, w)`, with a weight above 0. Not pure virtual, or
  existing sinks do not compile anymore.
- **Sources** can call it for every operation. The sink that reads them is ours.
- **Results**: only with an option, off by default. A default that converts within
  `conic_to` is not enough: `source` is called once for each command, so every cubic needs
  its own time range. `PathGraph::write_to_sink` has to convert instead, with a tolerance
  that it does not get yet.
- **Between steps** of more than two paths, conics are always kept. The graph is not
  written to a sink there.
- **Invalid weights** (zero, negative, NaN) need a new status, as for coordinates.
- **C API**: a new command `FLBOOL_CONIC_TO = 5`. All `coords` are points so far, and
  `coord_count` is documented as twice their number. So weights should be a separate array.
  A new field at the end of `flbool_path` changes the size of an array of paths, which has
  no `size` like the options have. That breaks the ABI, so it needs a new function, unless
  breaking it is still fine.
- **Python and TypeScript** follow the C API: a method, an option, and the weights. Python
  has a table with the numbers per command that assumes points.

## What each step needs

`Curve` is a variant of line, quad and cubic. Most code visits it, so the compiler finds
many of the places, but not those with `std::get_if`. About 20 files name a quad or cubic.

**The weights decide how much work the rest is.** With one weight, a part of a conic has to
be normalized, and then times are not linear: the same relative time in a quarter arc of
radius 300, and in the half that was split off, is up to 470 pixels apart. Cookies,
halving, stitching, sources and twins all map times linearly. With a weight for each point
(a quad in homogeneous coordinates), `split_between` is the same as for quads and stays
linear.

| Step | Now | For conics | Size |
|------|-----|------------|------|
| `Bezier` type | `fl_bezier` | Value, derivative, split, bounds, reverse. The derivative is a fraction, its zeros are those of a quadratic | Medium |
| Reading | `GraphBuilder`, `CurveCtrl` | Control point and weights. `is_within` | Small |
| Curves on a line | `fl_folded_curves` | Same idea, other equation | Small |
| Vertices on curves | `VertexIndex::find_on` takes a cubic | Control box and halving work with positive weights. `closest_time` needs value and derivative | Small |
| Monotonic splits | By control points, or by halving | Cut at the extremes, at most one per axis with positive weights | Small |
| Flattening | Cubics are halved, then replaced by two quads | The same with one quad for each part. `MonoCubicRef` and `halve_cubic` become general | Medium |
| Sharing | `CurvePart` has a cubic | Compare conics with conics, see below | Small |
| Sweep, slivers | Lines and cookies | Nothing. Only the size of a figure | – |
| Stitching | `Curve::compare`, `CurveFollower` with control points of cubics | Compare weights. The bound on the distance between two cubics does not hold for conics | **Large** |
| Corners to crossings | Newton with value and derivative | Another type for the templates | Small |
| Source tracking | Linear times | Nothing inside. A caller with one weight can not use our times: document it, or convert them | Medium |
| `signed_area` | Exact for cubics | Closed form with an arc tangent, or numeric | Small |
| `bounds`, `winding_at` | Exact | Simpler than for cubics, as everything is quadratic | Small |
| `clip_lines` | Parts of the original | Nothing else | – |

Sizes are assumptions. For comparison, leaving cubics whole until they are flattened
(`df6f277`) changed 250 lines, and splitting at vertices about 460, both with tests.

**Stitching** is the open question. It follows a curve along pieces of others, which may be
of another type: an arc next to a cubic of the same circle. `to_cubic` is not possible for
conics without an error. An idea is to compare points like in the first part of this plan.
That could then replace the control points for all curves.

**Conformance**: a command for conics in the case format, in the reader, `verify.cc` (which
flattens inputs and results with its own code), the report and `random.cc`. Variants rotate
and scale, which keeps the weights. Other libraries that are tested with the cases may not
support them, so they need `Unsupported`.

## Which arcs are equal

The concern: the same arc can have other weights and times, or other ends.

- **Other ends** are solved already. If both are on the same circle, every end of one arc
  that is within the other is a vertex on it, and it is split there. So where they
  overlap, both have parts with the same ends.
- **Other weights** are not a problem if they are normalized before comparing: with weights of
  1 at both ends, there is only one control point and one weight for an arc below 180°. So
  matching control points, as for cubics, is enough. It works better than there, where the
  same shape can have different ones.
- **Times** are the rest. Two equal parts can have different weights at their ends, so
  `to_twin` can not map linearly. The exact map is a fraction of two linear functions, with
  the ratio of the weights at the ends.
- **Tolerance**: half a pixel for the control point. The weight needs its own limit, from how
  far it moves the middle of the arc.
- **Precision**: vertices are found up to 0.1 pixels away. A source with 32 bit floats is
  off by about 0.003 pixels at 300 units (assumption, from their precision).
- **An arc and a cubic** of the same circle have different types. They can only be equal by
  shape.

So there is no need to look for equal circles by center and radius. It would only find more
if vertices were missed.

**Results** should have the 6 commands of a whole circle, where Skia has 10 to 14. Where two
curves are equal, that of the first path is used, and its parts are stitched. With cubics,
this gives 6 already for 1° and 45°. That conics do the same is an assumption.

## Steps

Each is useful, or at least correct, on its own.

1. - [ ] **Compare shapes** of cubics, with a map of times that is not linear. Then
         measure again. If the circles that matter are fast enough, stop here.
2. - [ ] **Decide if there is a caller** that needs conics, and which: speed alone, or conics
         in results. If it is only speed, step 6 is not necessary.
3. - [ ] **The curve type** with its math, and unit tests against points on real circles.
         Not used by anything yet.
4. - [ ] **Conformance format** and checker, before the implementation. Convert conics to cubics
         in `subject_flbool.cc` at first.
5. - [ ] **Conics as input**: all steps of the table, results as cubics. Benchmarks for
         rotated circles, ellipses and rounded rectangles.
6. - [ ] **Conics in results**, with the option.
7. - [ ] **C API and bindings**, and a helper for SVG arcs.

## Risks

- **Everything gets slower.** A cubic has 8 numbers and a conic with three weights 9, so
  `Curve` gets larger for all types. Two weights are enough if the first one is always 1,
  and scaling all of them does not change times. Run `flbool_bench` after steps 3 and 5: all
  results have to keep their bits.
- **Stitching** may need a new way to compare curves for all types. That changes results.
- **Flattening** needs a bound for the error of a quad. Skia has a known formula for one
  weight. For three, normalize first.
- **Extreme weights** put nearly all of a curve into a tiny part of its time. Limit them, or
  split such curves first.
- **The gain is an assumption.** 4 to 6 µs follow from equal cubics, not from a prototype. A
  prototype of step 5 that skips stitching would show it early.

## Out of scope

- Arcs as their own type inside, with center and angles.
- Finding circles in cubics and turning them into conics. That guesses what the caller meant.
- Small shifts, and other curves that are more than half a pixel apart.
- Intersecting conics directly. They are flattened like all other curves.
- Conics with a weight of 0 or less, which are arcs of 180° or more.
