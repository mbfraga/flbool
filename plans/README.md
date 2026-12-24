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

1. [Tangents on fine grids](fine-grid-tangents/README.md): an absolute epsilon
   that may pick the wrong direction for tiny curves
2. [Error handling](error-handling/README.md): say what went wrong, and do not
   return success after an internal failure
3. [Test coverage](test-coverage/README.md): tests that check nothing, and cases
   that are missing
4. [Tolerance defaults](tolerance-defaults/README.md): the defaults and
   `with_pixel_tolerance(1)` disagree
5. [Benchmarks](benchmarks/README.md): more than circles, and a baseline
6. [Stitching within a path](stitching-within-a-path/README.md): outlines of one
   path that almost overlap still come out in pieces
7. [Edge store](edge-store/README.md): the TODOs left in the code
8. [Release](release/README.md): what to do before the first one. Last because it
   depends on others, not because it matters least

## Not planned

- **Intersecting monotonic quads without flattening.** The sweep uses the flattened
  lines, so a point on the true curve may miss their pixels. Flattening and
  intersecting is also only 15 to 26% of the time of a union of two circles. Only
  worth it if the sweep itself works on curves.
- **Arcs.** Little benefit once shapes are clipped. Sources can convert them to
  cubics.
