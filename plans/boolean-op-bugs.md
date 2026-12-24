# Boolean op bugs to check

Recorded 2026-12-23 against `104f313`. Nothing here is fixed yet. Line numbers
refer to that commit.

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

- [ ] **1. The sweep misses intersections.** `fl_stable_snap_round.cc:189-299`
  - Crossings are never queued as events, so the status order is not swapped and
    new neighbours after a crossing are never tested (see the
    `// intersection branch?` comment at :296).
  - Check: `kNewCreateIntersectionsAlgo = false` fixes all polygon and quad cases.
  - Options: add crossing events, or keep the all-active-pairs loop for now. The
    old loop was not slower on two convex n-gons up to 3200 points, but that case
    has few active edges. Benchmark a dense one.
  - Repro: star `(50,0) (80,95) (2,35) (98,35) (20,95)` with rect `30,30 40x40`.

- [ ] **2. Line x quad hits do not flatten the quad.** `fl_stable_snap_round.cc:139-152`
  - The hit is computed on the true curve, but `create_sweep_event_queue` then
    uses the quad's chord (:726-730), which can miss that pixel.
  - Check: flattening the quad, as the quad x quad branch does, fixes it.
  - Repro: circle `100,100 r=80` with rect `0,90 200x20`: union is 45% wrong.

- [ ] **3. Cubics are never subdivided.** `fl_path_simplify.h:90-97`
  - `quadMid` is algebraically equal to `cubicMid`, so the measured error is
    always about 0. Every cubic becomes two quads (before monotonic splits) and
    `m_simplify_tolerance` has no effect.
  - Check: measuring at t=0.25 and t=0.75 instead makes the tolerance work.

- [ ] **4. `GraphBuilder` loses its start node.** `fl_path_graph_storage.cc:57-72`
  - Returning to the start point sets `m_last_move_node_id = -1`. If the figure
    continues, its next return to the start creates an edge to node -1, which is
    silently inactive.
  - Drawing after `close()` without `move_to` has a related bug: a node is added
    but `m_current_node_id` stays -1, so the first edge is lost.
  - Check: fixing both took grid polygons (5 and 8 points, 300 pairs each) from
    5 and 20 bad to 0, with 1-3 also patched.

- [ ] **5. Stitching corrupts some cubic results.** `fl_path_graph_cookie_util.cc`
  - With 1-4 patched, 15 of 300 cubic pairs were bad; with `m_stitch = false`, 0.
  - Likely cause, not verified: `areTriviallyContiguous` (:267) merges pieces of
    the same curve without checking that their time ranges touch. If a
    self-crossing loop is dropped, the pieces either side get merged and the loop
    comes back.

- [ ] **6. Empty operands ignore the operator.** `fl_boolean_op.cc:174-178`, `:322-327`
  - `A n empty` and `empty \ B` return the non-empty path. The public API skips
    empty paths, so it needs the same fix.
  - The early return also skips resolving self-intersections, as does passing a
    single path (:297).

## Confirmed, smaller

- [ ] `fl_bezier.h:216`: `Bezier3::bounds()` starts from p0/p1, not p0/p3. Not
      used by the algorithm today.
- [ ] `fl_bezier.h:120`: `Bezier2::bounds()` returns early if *either* axis is
      linear, dropping the other axis' extremum. Used for the quad x quad reject.
- [ ] `fl_bezier.h:157`: `Bezier2::split_at_half()` multiplies `p01 * p12` instead
      of adding. Currently unused.
- [ ] `fl_boolean_op.cc:314`: all-empty input returns -1; the docs say no-op.

## Found by reading, not tested

- [ ] `fl_boolean_op.cc:298`: a single null path is dereferenced.
- [ ] `fl_path_graph.cc:249-256`: the `QUAD` case falls through to `CUBIC` and
      emits an extra `line_to`. (Seen in output as a zero-length line.)
- [ ] `fl_path_graph.cc:86,91`: `mTo`/`mFrom` are swapped, so
      `edgesBetweenNodes` misses edges and duplicate lines are not rejected.
- [ ] `fl_path_graph.cc:596-603`: the edge is deactivated before its node ids are
      read, so orphan nodes are never removed.
- [ ] `fl_path_graph_cookie_util.cc:442`: passes `Node`s as `NodeId`s through
      `operator bool`. Make that operator `explicit`.
- [ ] `fl_path_graph.cc`, `connectNodes`: `!fromNode` tests a pointer that is
      never null.
- [ ] `fl_types.h:37-38`: `e_FL_END_BRANCH` and `e_FL_KILL_VISIT` are both 1.
- [ ] `fl_stable_snap_round.cc:515-541, 614-616`: the pin search and the magnet
      y-reject are commented out. No failure was traced to either.
- [ ] `fl_boolean_op.cc:210, 220`: linear point lookup and a full status sort per
      event. Fine in the cases timed; check dense inputs.

## Tests

- [ ] `simple_boolean_ops.t.cc` and `edge_store.t.cc` only write PNGs. All 32
      assertions in the suite are in `snap_round_pixels.t.cc`, so none of the
      above can fail a test.
- [ ] Add the winding comparison described above as a test, with the repros here
      as fixed cases. Do this first.
