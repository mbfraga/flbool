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

- [Performance](performance/README.md): where the time goes, and what to do about it
- [Simpler data](simpler-data/README.md): structures that are more complicated than
  what they are used for
- [Blend2D upstream](blend2d-upstream/README.md): what only a contribution to Blend2D
  would need

## Not planned

- **Stitching within a path.** Only helps if near copies are drawn into one path. See
  [the measurements](archive/stitching-within-a-path/README.md).
- **Intersecting monotonic quads without flattening.** The sweep uses the flattened
  lines, so a point on the true curve may miss their pixels. Flattening and
  intersecting is also only 15 to 26% of the time of a union of two circles. Only
  worth it if the sweep itself works on curves.
- **Arcs.** Little benefit once shapes are clipped. Sources can convert them to
  cubics.
