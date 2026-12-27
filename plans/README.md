# Plans

What is left to do, and why. Every plan has its own directory here, with a
`README.md` and anything else that belongs to it (measurements, sketches, cases).

- **To add a plan**, create `plans/<name>/README.md` and register it below. A plan
  that is not in the list does not exist.
- **The order is the priority**, highest first. To change the priority, move the
  line.
- **When a plan is done**, or given up on, move it to `archive/` and remove its
  line.

## Active

- [Queries](queries/README.md): where outlines cross. Overlap, area, bounds and points in a
  path are done
- [Small curves](small-curves/README.md): only flatten curves where something is close. A
  draft is done, and needs a review
- [Performance](performance/README.md): where the time goes, and what to do about it

## Later

- [Later](later/README.md): nesting of holes, dividing shapes, a path type, and one sweep
  for many paths. Not anytime soon

## External

- [Blend2D upstream](blend2d-upstream/README.md): what only a contribution to Blend2D
  would need

## Not planned

- **Stitching within a path.** Only helps if near copies are drawn into one path. See
  [the measurements](archive/stitching-within-a-path/README.md).
- **Intersecting monotonic quads without flattening.** The sweep uses the flattened
  lines, so a point on the true curve may miss their pixels. Curves are only flattened
  where something is close, see [small curves](small-curves/README.md), so there is less to
  gain than before. Only worth it if the sweep itself works on curves.
- **Arcs.** Little benefit once shapes are clipped. Sources can convert them to
  cubics, and could restore them with [source tracking](archive/source-tracking/README.md#arcs).
- **Transforms.** A source can transform its points while it writes them, which is exact
  for lines, quads and cubics.
- **Offsets, strokes, Minkowski sums and triangulation.** Other problems than boolean
  operations. Resolving a single path helps to clean up the offsets of another library.
