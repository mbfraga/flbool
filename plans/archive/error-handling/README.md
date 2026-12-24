# Error handling

## Now

- `boolean_op` returns a `BooleanStatus`, which says what is wrong with the input.
- Internal failures are only caught by `FL_ASSERT`. With asserts on, that stops the
  program using the library. With asserts off, the code carries on: for example,
  the sweep in `src/fl_boolean_op.cc` skips an edge if its left event is missing,
  and `boolean_op` still returns `Ok`.

## Steps

### 1. Say what is wrong with the input

- [x] Return an enum: ok, no result, invalid tolerance, invalid coordinate.
- [x] Update the README and the conformance subject. This changes the API, so do it
      before a release.

### 2. Internal failures

- [x] List the `FL_ASSERT(false)` in `src/`, and sort them into those that can be
      ignored safely and those that make the result wrong. See below.
- [x] Decide what the caller gets. A slightly wrong result is fine, so the code
      carries on and writes it. Failures are not reported, to keep it fast and
      simple. Asserts are there to find them during development.
- [x] Check that it is safe to carry on. Every 2nd or 7th call was made to fail, at
      one place at a time, in a copy with asserts off and with the address and
      undefined behavior sanitizers. No conformance case crashed or timed out,
      except for the last row of the first table. That one can not happen, as
      `connectNodes` checks the nodes first. If that changes, `findSides` has to
      handle edges without an adjacency: it reads freed memory otherwise.

## Failed asserts

By reading the code, as none of them fail in the tests. This is what happens with
asserts off.

Make the result wrong:

| Where | What happens |
|-------|--------------|
| `boolean_op`, segment not in the status | The edge is lost, and if the segment is there after all, its winding stays |
| `create_sweep_event_queue`, no split segment | Part of an outline is lost before the sweep |
| `split_and_cache_quad_at` (2) | The caller skips the pair, so an intersection is lost |
| `simplify_graph_to_store`, no quad or cubic (2) | The curve is lost. Can not happen now, as the type was just checked |
| `findPiece`, and `time_range_at` which it calls | The curve is replaced by a line |
| `addEdgeToAdjacencyLists` (3), and `calculateAngles` which it calls | The edge is lost when tracing paths |

Can be ignored:

| Where | What happens |
|-------|--------------|
| `create_intersections`, left side not found | Nothing to remove from the status |
| `Limits::maxWidth` | The sliver is kept |

The asserts with a condition are not in the tables. They check what the caller has to
guarantee, or have a fallback (`angleOf`, `pathIdOf`, `flatten_curve_incremental`).
