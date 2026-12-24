# Simpler data

Data structures that are more complicated than what they are used for. Everything
here is worth it for flbool alone. Some of it also makes a port easier, see
[Blend2D upstream](../../blend2d-upstream/README.md), but that is not a reason to do it.

Found while comparing flbool with Blend2D at `4a46c5e`. Nothing is measured yet.

## Rules

- No step may change a result, not even the last bit. `flbool_bench --compare` shows
  which results changed.
- One commit each. Drop a change if the code does not get simpler or faster.
- flbool keeps using the standard library. Its own containers, or doing without
  `std::vector`, only make sense for the port.

## Already in the performance plan

[Step 3](../../performance/README.md#3-fewer-allocations) has these, so they are tracked
there and not here. They are the best place to start:

- Adjacency lists in one array, instead of two vectors per node.
- One vector for the edges of all segments in `findAllPaths`.
- Flattening and simplifying into a vector that is reused.

## Steps

### 1. Sweep events

The intersection queue has its own small event since `6b25bd3`, so `EdgeSweepEvent` is
only used with `SweepEventInfo`.

- [x] Make it a plain struct, without the template and the `EdgeData` wrapper. Answers
      both TODOs, in `fl_edge_sweep_event.h` and `fl_stable_snap_round.h`. It keeps a
      constructor, as the total is 2 to 4% slower in most cases without it.

### 2. Graph edges

`CurveCtrl` is a variant of five types, but a graph only ever needs some of them: a
cookie for every edge between the sweep and stitching, and a line, quad or cubic
everywhere else. So all code has to handle cases that can not happen, such as a
cookie in `write_to_sink`, or a missing one in `pathIdOf` and `findPiece`.

- [x] Separate edge data for the two: `RawGraph` has curves and `RawCookieGraph` has
      cookies, with the nodes and edges in a common base. No template needed. It is
      1.2% faster on average, about what the asserts of step 3 cost.
- [x] Remove `NO_OP` and `COOKIE`. The whole `CurveCmd` went away.
- [x] `type()` and then `get_if` checked the same thing twice, with a fallback that
      was never used. Only `get_if` is left.

### 3. Lookups by id

- [x] `nodeById`, `edgeById` and `edgeDataById` return a static null object for ids
      that do not exist. No caller relied on it, so they assert and index directly.
      The asserts make the total about 1% slower on average, without them it is about
      1% faster than before. The two static vectors in `AdjacencyLists` went away
      with the flat lists.

### 4. Small things

- [x] `fl_types.h` only has `Error`, and only `pushList` returned it, to a caller that
      ignored it. `pushList` went away with the flat lists, and now the file too.
- [x] Remove `rectify_min_max` and `Rect::containsPoint`, which nothing uses.
- [x] `fl_assert.h` includes `<iostream>` in every file if asserts are on. `fprintf` is
      enough.

## Not worth it

- **Replacing `std::optional`, `std::pair` and `std::span`.** They are clear, and cost
  nothing here.
- **Replacing the variants in `Curve` and `LineOrMonoQuad`.** All of their types are
  used, and `std::visit` is a good fit. Only the port needs it.
- **A balanced tree for `SweepStatus`.** See
  [step 5 of the performance plan](../../performance/README.md#5-many-active-segments).
