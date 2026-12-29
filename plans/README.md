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

- [Manual validation](manual_validation/README.md): which files were reviewed by hand
- [Publishing](publishing/README.md): releases of the library, and packages for Python,
  TypeScript and Rust

## Later

- [Later](later/README.md): nesting of holes, dividing shapes, where outlines cross, a path
  type, one sweep for many paths, and small ideas for curves. Not anytime soon

## External

- [Blend2D upstream](blend2d-upstream/README.md): what only a contribution to Blend2D
  would need

## Not planned

- **Stitching within a path.** Only helps if near copies are drawn into one path. See
  [the measurements](archive/stitching-within-a-path/README.md).
- **Intersecting monotonic quads without flattening.** The sweep uses the flattened
  lines, so a point on the true curve may miss their pixels. Curves are only flattened
  where something is close, see [small curves](archive/small-curves/README.md), so there is less to
  gain than before. Only worth it if the sweep itself works on curves.
- **Conics.** Exact circles and ellipses, so that rotated ones are equal. Few shapes gain
  from it, and it is a large change. See [the plan](archive/conics/README.md), in case
  someone needs exact conics in results.
- **Vectorization.** Only helps with many active segments, and needs intrinsics for every
  platform. See [the measurements](archive/vectorization/README.md).
- **Transforms.** A source can transform its points while it writes them, which is exact
  for lines, quads and cubics.
- **Offsets, strokes, Minkowski sums and triangulation.** Other problems than boolean
  operations. Resolving a single path helps to clean up the offsets of another library.
