# Tangents on fine grids

**Done.** It does happen: with random curves scaled by 2^-40, up to 56% of the
operations wrote different figures than at a normal scale. Polygons never did. The
epsilon is now relative to the coordinates, as rounding errors are, and results at
scales of 2^-10 to 2^-40 are the same bit by bit. The rest is the original plan.

`tangent_start` and `tangent_end` in `src/fl_bezier.cc` skip a control point if it
is within 1e-10 *units* of the endpoint. The epsilon is absolute, so for tiny
curves it skips control points that do matter. A TODO there already doubts it.

Other absolute epsilons caused wrong results on fine grids, see
[the file review](file-review.md). This one was not reproduced yet.

## Where it matters

`calculateAngles` in `src/fl_path_graph.cc` turns the tangents into angles, which
`findAllPaths` uses to pair edges at nodes with several of them. A wrong angle can
pair the wrong ones. The region stays the same, but its figures may be split or
joined differently.

## Steps

- [x] Reproduce it: curves that meet at a node, with control points less than 1e-10
      apart, on a grid of 1e-12. Compare the figures with those of the same shape
      at a normal scale.
- [ ] (Does not apply) If it can not happen, say why in a comment, remove the TODO, and stop here.
- [x] Otherwise make it exact, or relative to the size of the curve.
- [x] Add the reproduction as a test.

## Risks

- With an exact compare, a control point that is only off by rounding gives a
  random direction. That is what the epsilon prevents, so relative may be better.
