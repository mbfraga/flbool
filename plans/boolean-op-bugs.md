# Boolean op bugs to check

Recorded 2026-12-23 against `104f313`. Line numbers refer to that commit.

**Status (2026-12-23):** checked items are fixed. All the random pairs in the
table below now give 0 bad, as do 4800 more pairs with other seeds and point
counts. The conformance cases (`conformance/`) have no wrong results. Nothing
is open.

**How these were found.** A probe ran the public `boolean_op` on random shape
pairs with all 5 operators and default options, and compared nonzero
point-in-path results of the output with the boolean of the inputs. Points
within 0.5 units of an input edge were skipped. A pair is "bad" if any operator
gets more than 1% of the sample points wrong.

| Random pairs (150 each)          | Bad now | Bad with 1-3 patched |
|----------------------------------|--------:|---------------------:|
| Convex 7-gons                    |       0 | not rerun |
| Circle + circle                  |       0 | 0 |
| Self-crossing polygons, 4 points |      61 | 0 (1-2 only) |
| Self-crossing polygons, 7 points |     137 | 0 |
| Polygons on a 20-unit grid       |      94 | 2 (0 with 4 as well) |
| Circle + polygon                 |      72 | 0 |
| Closed quad paths                |      60 | 0 |
| Closed cubic paths               |     117 | 8 (0 with stitching off) |

The patches were diagnostic, not proposed fixes. In particular, 1 was "patched"
by switching back to the old all-active-pairs loop.

## Wrong output: confirmed by patching

- [x] **1. The sweep misses intersections.** `fl_stable_snap_round.cc:189-299`
  - Crossings are never queued as events, so the status order is not swapped and
    new neighbours after a crossing are never tested (see the
    `// intersection branch?` comment at :296).
  - Check: `kNewCreateIntersectionsAlgo = false` fixes all polygon and quad cases.
  - Options: add crossing events, or keep the all-active-pairs loop for now. The
    old loop was not slower on two convex n-gons up to 3200 points, but that case
    has few active edges. Benchmark a dense one.
  - Done: went back to the all-active-pairs loop, plus a bounding box reject. The
    Bentley-Ottmann version is still there, disabled. It took 6 ms of a 1.2 s
    operation with 600 lines and 44k crossings, so it is not the bottleneck.
  - Repro: star `(50,0) (80,95) (2,35) (98,35) (20,95)` with rect `30,30 40x40`.

- [x] **2. Line x quad hits do not flatten the quad.** `fl_stable_snap_round.cc:139-152`
  - The hit is computed on the true curve, but `create_sweep_event_queue` then
    uses the quad's chord (:726-730), which can miss that pixel.
  - Check: flattening the quad, as the quad x quad branch does, fixes it.
  - Repro: circle `100,100 r=80` with rect `0,90 200x20`: union is 45% wrong.

- [x] **3. Cubics are never subdivided.** `fl_path_simplify.h:90-97`
  - `quadMid` is algebraically equal to `cubicMid`, so the measured error is
    always about 0. Every cubic becomes two quads (before monotonic splits) and
    `m_simplify_tolerance` has no effect.
  - Check: measuring at t=0.25 and t=0.75 instead makes the tolerance work.

- [x] **4. `GraphBuilder` loses its start node.** `fl_path_graph_storage.cc:57-72`
  - Returning to the start point sets `m_last_move_node_id = -1`. If the figure
    continues, its next return to the start creates an edge to node -1, which is
    silently inactive.
  - Drawing after `close()` without `move_to` has a related bug: a node is added
    but `m_current_node_id` stays -1, so the first edge is lost.
  - Check: fixing both took grid polygons (5 and 8 points, 300 pairs each) from
    5 and 20 bad to 0, with 1-3 also patched.

- [x] **5. Stitching corrupts some cubic results.** `fl_path_graph_cookie_util.cc`
  - With 1-4 patched, 15 of 300 cubic pairs were bad; with `m_stitch = false`, 0.
  - Likely cause, not verified: `areTriviallyContiguous` (:267) merges pieces of
    the same curve without checking that their time ranges touch. If a
    self-crossing loop is dropped, the pieces either side get merged and the loop
    comes back.
  - Done: that was the cause. Pieces only merge if the part of the curve between
    them is smaller than 4 snap rounding pixels.

- [x] **6. Empty operands ignore the operator.** `fl_boolean_op.cc:174-178`, `:322-327`
  - `A n empty` and `empty \ B` return the non-empty path. The public API skips
    empty paths, so it needs the same fix.
  - The early return also skips resolving self-intersections, as does passing a
    single path (:297).
  - Done, except for a single path: that is still copied as is, which is what the
    docs promise.

## Confirmed, smaller

- [x] `fl_bezier.h:216`: `Bezier3::bounds()` starts from p0/p1, not p0/p3. Not
      used by the algorithm today.
- [x] `fl_bezier.h:120`: `Bezier2::bounds()` returns early if *either* axis is
      linear, dropping the other axis' extremum. Used for the quad x quad reject.
- [x] `fl_bezier.h:157`: `Bezier2::split_at_half()` multiplies `p01 * p12` instead
      of adding. Only used by the test image tools.
- [x] `fl_boolean_op.cc:314`: all-empty input returns -1; the docs say no-op.

## Found by reading, not tested

- [x] `fl_boolean_op.cc:298`: a single null path is dereferenced.
- [x] `fl_path_graph.cc:249-256`: the `QUAD` case falls through to `CUBIC` and
      emits an extra `line_to`. (Seen in output as a zero-length line.)
- [x] `fl_path_graph.cc:86,91`: `mTo`/`mFrom` are swapped, so
      `edgesBetweenNodes` misses edges and duplicate lines are not rejected.
- [x] `fl_path_graph.cc:596-603`: the edge is deactivated before its node ids are
      read, so orphan nodes are never removed.
- [x] `fl_path_graph_cookie_util.cc:442`: passes `Node`s as `NodeId`s through
      `operator bool`. Make that operator `explicit`.
- [x] `fl_path_graph.cc`, `connectNodes`: `!fromNode` tests a pointer that is
      never null.
- [x] `fl_types.h:37-38`: `e_FL_END_BRANCH` and `e_FL_KILL_VISIT` are both 1.
- [x] `fl_stable_snap_round.cc:515-541`: the pin search is commented out. No
      failure was traced to it, also not with 40-point polygons, 15-point quad
      and 10-point cubic paths. (The magnet y-reject at :614-616 is back.)
  - Do not just uncomment it: its side check (`a1 * a2 >= -1e-12`) splits when the
    pin stays on the same side after rounding. The older
    `add_segment_candidate` splits when it changes sides (`a1 * a2 <= 0`).
  - Done: it did cause failures, but only for input points on the snap rounding
    grid, which the probe rarely had. With integer polygons and a grid of 1, 5 of
    9000 pairs were bad (up to 3.9% wrong), now 0. Segments now split at the pin
    itself, furthest one first, if they would change sides or land on it.
  - Magnets had a related problem: a segment that grazes a magnet's pixel could be
    rounded to the pixel next to it. They are now split at the magnet itself.
- [x] Rounded segments could still cross in very crowded cases (20-point polygons
      on a 30x30 grid: 83 of 1000 pairs).
  - It did cause wrong output, but too little for the probe: slivers of up to
    0.17% of the area, and open figures in 46 of the 1000 pairs.
  - Cause: an edge through the corner of four pixels touched all of them, in
    arbitrary order, so two edges could each connect a different diagonal.
  - Done: pixels are offset by about 1e-6 of a pixel (`kPixelShift`), in rounding
    and in the pixel test, so edges between grid points miss the corners. Now 0
    crossings and 0 open figures. Covered by `snap_round_segments.t.cc`.
- [x] `fl_boolean_op.cc:210, 220`: linear point lookup and a full status sort per
      event. This dominates dense inputs: most of the 1.2 s in the case under 1.
  - Done: binary insertion and a hash map. See Performance.

## Found by the conformance cases

- [x] Open figures were not closed, so everything to one side of the gap got the
      wrong winding (`open-figures`). `GraphBuilder` now closes them on `move_to`
      and at the end.
- `circle-rotated-onto-itself` is still reported as MESSY for `a-b` and `b-a`:
  slivers thinner than the tolerance. The conformance README accepts those as
  rounding, and they only fail with `--strict`.

## Found while reviewing files

- [x] Stitched loops could leave figures open, and curves of a few pixels could lose
      regions. See `fl_path_graph_cookie_util.cc` in `file-review.md`, which has
      the remaining open findings.

## Performance

Union of two random paths, in ms:

| Points per path          | Before | Now |
|--------------------------|-------:|----:|
| Polygon, 150             |     76 |  14 |
| Polygon, 300             |    863 |  88 |
| Quads, 75 (37 curves)    |    785 | 434 |

Quads were then sped up further, with identical output. Each flattened quad was
tested against every segment of the others, but monotonic runs can be skipped by
their bounds (`intersect_monotonic_runs`). Union, in ms, with a flatten
tolerance of 0.01 unless noted:

| Random paths               | Before | Now | Flatten tolerance 0.5 |
|----------------------------|-------:|----:|----------------------:|
| 37 quads, 200 units wide   |    578 |  29 |                     6 |
| 37 quads, 1000 units wide  |    413 |  59 |                     9 |
| 200 short quads            |    258 |  84 |                    11 |
| 20 cubics                  |     24 |  16 |                     3 |

Then `create_sweep_event_queue`, again with identical output. It checked every
magnet in the x range of a segment. `PixelIndex` puts them in columns sorted by
y, so a segment only looks at magnets near itself. In ms, with the default
flatten tolerance of 0.1:

| Random paths (500 units wide unless noted) | Queue before | Queue now | Union before | Union now |
|--------------------------------------------|-------------:|----------:|-------------:|----------:|
| Polygon, 150                               |          9.3 |       4.3 |           15 |        10 |
| Polygon, 300                               |           60 |        19 |           97 |        53 |
| Polygon, 600                               |          363 |        95 |          569 |       295 |
| 37 quads, 200 units wide                   |          5.7 |       3.9 |           11 |       9.2 |
| 37 quads, 1000 units wide                  |           10 |       7.4 |           18 |        16 |
| 200 short quads, 1000 units wide           |          112 |        52 |          192 |       130 |
| 20 cubics                                  |          4.1 |       3.1 |          7.6 |       6.7 |

Then the sweep in `boolean_op`, again with identical output. Stitching and
writing were never the problem: 3 ms at most in these cases. Each event moved
whole events around in the status, and right events searched it linearly.
`SweepStatus` sorts pointers, finds segments with a binary search and keeps the
windings in separate arrays. In ms:

| Random paths (500 units wide unless noted) | Sweep before | Sweep now | Union before | Union now |
|--------------------------------------------|-------------:|----------:|-------------:|----------:|
| Polygon, 150                               |          4.4 |       2.6 |           10 |       8.5 |
| Polygon, 300                               |           28 |        12 |           52 |        37 |
| Polygon, 600                               |          200 |        60 |          317 |       176 |
| Polygon, 1200                              |         1621 |       316 |         2106 |       803 |
| Polygon, 5000 short edges, 1000 units wide |          9.6 |       6.0 |           25 |        22 |
| 37 quads, 200 units wide                   |          2.2 |       1.7 |          8.2 |       7.8 |
| 200 short quads, 1000 units wide           |          5.1 |       5.0 |           22 |        22 |

Then the final sort of the queue, again with identical output. Moving 88 byte
events was not the main cost: sorting 24 byte keys and copying the events once was
slower overall. Avoiding comparisons does help: points are on the snap rounding
grid, so `sorted_queue` radix sorts them, and only compares events at the same
point. Queues under 1024 events are still sorted directly. In ms:

| Random paths (500 units wide unless noted) | Queue before | Queue now | Union before | Union now |
|--------------------------------------------|-------------:|----------:|-------------:|----------:|
| Polygon, 150                               |          4.6 |       3.3 |          7.5 |       6.1 |
| Polygon, 300                               |           21 |        15 |           33 |        27 |
| Polygon, 600                               |          100 |        87 |          175 |       163 |
| Polygon, 1200                              |          433 |       384 |          830 |       781 |
| Polygon, 5000 short edges, 1000 units wide |          7.3 |       5.1 |           21 |        19 |
| 37 quads, 200 units wide                   |          3.4 |       2.4 |          7.8 |       6.8 |
| 37 quads, 1000 units wide                  |          6.7 |       4.9 |           14 |        12 |
| 200 short quads, 1000 units wide           |          7.9 |       6.0 |           18 |        16 |
| 20 cubics                                  |          3.2 |       2.3 |          7.2 |       6.3 |

That needed 11-25% more memory, as it held two copies of the events and the keys.
Now edges are rounded into `CookiedEdge`s first, one per edge, and events are only
created once their order is known. Output is identical. Peak heap of one union in
MB, and the time of the first union in a new process in ms:

| Random paths (500 units wide unless noted) | Heap before radix sort | Heap with it | Heap now | Union with it | Union now |
|--------------------------------------------|-----------------------:|-------------:|---------:|--------------:|----------:|
| Polygon, 150                               |                    9.2 |           11 |      7.3 |           8.5 |       7.5 |
| Polygon, 300                               |                     37 |           45 |       29 |            36 |        31 |
| Polygon, 600                               |                    146 |          182 |      139 |           173 |       153 |
| Polygon, 1200                              |                    582 |          721 |      543 |           791 |       710 |
| 37 quads, 1000 units wide                  |                     25 |           27 |       21 |             - |         - |

Careful when timing repeated calls: glibc may return memory to the system after each
one, depending on the sizes of earlier allocations. That can make unions of 150 to
300 points look 15% slower when they are not. Compare first calls, or set
`MALLOC_MMAP_THRESHOLD_` and `MALLOC_TRIM_THRESHOLD_`.

- [x] `m_flatten_tolerance` is in snap rounding pixels, unlike the simplify and
      split tolerances. So the default of 0.01 was 1e-4 units, far finer than the
      rounding itself (up to half a pixel).
  - Done: documented, and the default is now 0.1. That takes a third of the time
    in the cases above (10, 19, 25 and 6 ms).
  - Checked with small shapes (radius 1 to 40) on the edge of big ones (400 and
    4000): distance to the true curves is the same as with 0.01. At 0.5 it is up
    to 30% more on average, though still below the rounding grid.

## Tests

- [x] `simple_boolean_ops.t.cc` and `edge_store.t.cc` only write PNGs. All 32
      assertions in the suite are in `snap_round_pixels.t.cc`, so none of the
      above can fail a test. (Now covered by `boolean_op_winding.t.cc` and
      `path_graph.t.cc`; those two still only write PNGs.)
- [x] Add the winding comparison described above as a test, with the repros here
      as fixed cases. Do this first.
