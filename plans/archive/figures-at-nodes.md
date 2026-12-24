# Figures at nodes

**Done.** 1 and 2 are fixed. 3 is only a comment in `calculateAngles`, as it hardly
matters now. Compared before and after on 4500 operations with random polygons, quads
and cubics: 399 have a different number of figures (2% more in total), and those that
cross themselves went from 13 to 0. The number of edges stayed the same everywhere, and
so did the region at 200 sampled points each. The rest is the original plan.

Where several figures meet at a node, `findAllPaths` in `src/fl_path_graph.cc` may
join them into one that crosses itself there. No wrong regions were found, only
figures that are joined or split in an odd way. Found at `856da6f`, while checking
the angles from `calculateAngles`.

## Causes

1. **Figures of two edges are split.** At a node with one edge in and one out, the
   walk stops if the next edge goes back to where the last one started. So a petal
   made of two curves is not seen as closed, and its halves are paired at the node.
2. **Pairing goes straight on.** It takes the smallest counter-clockwise turn from
   the direction of travel. With three or more figures at a node, that can cross the
   others. The sharpest left turn does not.
3. **Angles can be wrong.** `calculateAngles` mixes the snapped end points with
   control points of the original curve. If a control point is on the end point, or
   within a few pixels, the angle is mostly the error from rounding. This does not
   depend on the scale, and is not what `856da6f` fixed.

## Reproduce

Four petals, as the union with a rect far away. Gives one figure instead of four:

```
M100 100 Q140 80 180 100 Q140 120 100 100 Z
M100 100 Q120 140 100 180 Q80 140 100 100 Z
M100 100 Q60 120 20 100 Q60 80 100 100 Z
M100 100 Q80 60 100 20 Q120 60 100 100 Z
```

## Measured

Operations out of 6000 on random cubics, with grids of 1 and 0.01, and half of them
with control points on the end points. "Angle matters" means that the figures change
if the angle is taken from the curve 3 pixels away from the node:

| Variant              | Crosses itself | Angle matters |
|----------------------|---------------:|--------------:|
| Now                  |              5 |            53 |
| 1 fixed              |              3 |            14 |
| 2 fixed              |              0 |             7 |
| Both fixed           |              0 |             2 |

So 3 hardly matters once 1 and 2 are fixed.

## Steps

- [x] Add the petals as a test, and a check that figures do not cross at nodes to the
      random ones.
- [x] Fix 1: always continue at a node with one edge in and one out.
- [x] Fix 2: take the sharpest left turn.
- [x] Decide about 3. Fixing it needs the pixel size, or the curve before rounding. A
      comment in `calculateAngles` may be enough.

## Risks

- Figures of existing results change, also where they were fine. The tests and the
  conformance cases had not been run with the fixes yet.
