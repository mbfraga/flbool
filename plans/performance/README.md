# Performance

Where the time goes, measured at `3a7a9c6`, and what to do about it. Steps 1 to 5
are done, see [the results](#results). The measurements and weak points below are
from before that.

## Summary

- There is no single hot spot. In most cases 45 to 75% of the time is finding
  intersections and creating the queue, spread over sorting, looking up pixels and
  allocating memory.
- Four small fixes, with the same results to the last bit, save 7% on average and
  21% with 2500 small shapes.
- Two steps are quadratic in the number of segments that are active at the same
  time: finding intersections and the sweep. That is what makes large inputs slow.
- Compiler options are not the answer, see [below](#not-worth-it).
- `flbool_bench --compare` can be wrong by a lot on a machine that changes its clock
  speed. Fix that first, or the other steps can not be judged.

## Measurements

Ryzen 9950X3D, GCC 16, `-O3`, asserts on. In CPU cycles of the program itself, as
times were not usable: two runs of the same build differed by up to 2x, while the
spread that `flbool_bench` shows was mostly below 1%. In cycles, two runs differ by
less than 1% in most cases, and by up to 4% in the smallest.

### Steps

Percentage of the total. `read` is at most 2%.

| Case | kcycles | split | intersect | queue | sweep | slivers | stitch | write |
|------|--------:|------:|----------:|------:|------:|--------:|-------:|------:|
| `base/polygon/many/overlap` |   9996 |  4 | 30 | 32 | 12 |  3 |  7 | 10 |
| `base/quads/few/overlap`    |   1036 |  1 | 15 | 43 | 22 |  4 |  9 |  5 |
| `base/cubics/many/overlap`  |  59851 |  8 | 34 | 35 | 12 |  2 |  5 |  4 |
| `circles/radius_100`        |    245 | 13 | 16 | 34 | 20 |  4 |  9 |  5 |
| `glyphs/union_shifted`      |  20391 |  1 | 25 | 49 | 14 |  2 |  5 |  3 |
| `paths/30`                  |  25181 |  8 | 20 | 45 | 14 |  3 |  7 |  0 |
| `comb/50`                   |  39850 |  0 |  5 | 17 | 19 | 15 | 10 | 34 |
| `small_in_large/2500`       | 311683 |  6 | 48 | 19 | 15 |  1 |  6 |  4 |

### Allocations

| Case | split | intersect | queue | sweep | slivers | stitch | write |
|------|------:|----------:|------:|------:|--------:|-------:|------:|
| `base/cubics/many/overlap` | 20042 | 17771 |  51152 |  31877 |   66 |  42 |   2588 |
| `glyphs/union_shifted`     |  1189 |  3263 |  22024 |  10232 |  976 | 160 |   1240 |
| `comb/50`                  |   431 |    59 |   2018 |  40133 | 1024 | 264 | 157967 |
| `small_in_large/2500`      | 90061 | 40060 | 200016 | 200141 |    7 |  61 |  35062 |

### Scaling

Mcycles. "Bars" are horizontal bars that are all active at once, crossed by one
vertical bar. It is the worst case, and not in `flbool_bench` yet.

| Input | intersect | sweep | the rest | total |
|-------|----------:|------:|---------:|------:|
| Two zigzag polygons, 16000 points each |  27 |   8 |  45 |  80 |
| 1600 circles in a square               |  87 |  25 |  72 | 183 |
| 4900 circles in a square               | 349 |  91 | 247 | 687 |
| 1000 bars                              |  32 |  19 |  19 |  69 |
| 4000 bars                              | 452 | 247 |  90 | 789 |

Four times as many bars take 14 times as long to intersect, and 13 times as long to
sweep. Polygons with few active segments scale almost linearly.

### Prototype

Change of the total in cycles, compared with an unchanged build:

| Case | 1: active list | 2: small events | 3: no duplicates | 4: reuse splits | All |
|------|-----:|-----:|-----:|-----:|-----:|
| Unchanged build again, average |        |       |       |       | -0.6% |
| Average of all 32 cases     |  -1.1% | -0.9% | -2.5% | -3.1% |  -6.8% |
| `base/polygon/many/overlap` |   0.0% | -0.3% | -4.8% | -1.5% |  -8.2% |
| `base/cubics/many/overlap`  |  +0.7% | -0.4% | -0.1% | -1.4% |  -2.5% |
| `glyphs/union_shifted`      |  -0.2% | +0.4% | -4.8% | -1.8% |  -8.1% |
| `circles/equal`             |  -1.0% | +0.1% | -8.4% | -5.2% | -13.6% |
| `small_in_large/2500`       | -17.2% | -2.5% | -3.1% | -3.3% | -21.0% |

With 4000 bars, intersecting takes 74% less and the total 43% less. The results of
all 32 benchmark cases have the same bits as before, and the unit tests and
conformance cases pass.

## Weak points

1. **The active list** (`create_intersections`). Every new segment is compared with
   all active ones. For each, it looks up a `Rect` elsewhere in memory and checks if
   that is empty, and x, although active segments always overlap in x. Adding and
   removing also shifts the sorted list.
2. **Sorting for intersections** (`create_intersection_queue`). Sorts whole
   `EdgeSweepEvent`s, but only needs a point, a key and the side.
3. **Duplicate pixels** (`addEndpoint`). Consecutive segments share an endpoint, so
   almost every pixel is added twice, and then sorted.
4. **`process_segment`** allocates a vector of splits for every segment. Reusing one
   leaves 8 allocations in the queue step, instead of thousands.
5. **Pixel lookups** (`PixelIndex::visit_near`). At least two per segment, for magnets
   and for pins, and two more for each time it is split. Each does divisions and a
   binary search per column.
6. **The sweep status** (`SweepStatus`). Each event shifts three vectors, and right
   events sum the windings of all segments after theirs.
7. **Adjacency lists**. Two vectors per node, so two allocations or more for almost
   every node. They are made in the sweep, and again for the result and after
   removing slivers.
8. **`findAllPaths`** makes three vectors per piece between junctions, and two per
   junction. With many junctions, as in the comb, that is a third of the total.
9. **Slivers** in the comb take 15%, mostly in `findSliverEdges`, which searches
   sorted sides for each side.
10. **Nested vectors in the edge store**. Time ranges per curve, sub-ranges per piece,
    and a temporary vector for each quad that is split or flattened.

## Steps

One commit each. Compare cycles before and after, and drop the change if it does not
help. Steps 2, 3 and 5 must not change any result. If step 4 or 6 does, look at why.

### 1. Measure reliably

- [x] Let `flbool_bench` count cycles with `perf_event_open` where that is allowed,
      and fall back to time. Unprivileged programs can count their own by default.
- [x] Add the bars, as `active/1000` and `active/4000`.
- [x] Save a hash of every result, so that `--compare` shows if a change does not keep
      them the same.

### 2. The four small fixes

- [x] Active list: keep top, bottom and key together, only compare y, and remove by
      swapping with the last one. The order does not matter, as pixels are sorted
      later. Coordinates so large that the margin is lost to rounding may compare a
      few more pairs, which is harmless.
- [x] Small events for the intersection queue. No measurable difference, but kept
      because it is less code: `EdgeSweepEvent` only has one use now.
- [x] Skip a pixel if it is the same as the last one that was added.
- [x] Reuse the vector of splits.

### 3. Fewer allocations

- [x] Adjacency lists in one array, sorted by node, built once after the sweep.
- [x] `findAllPaths`: keep the edges of all segments in one vector, and refer to parts
      of it. Expected to help the comb most, up to 34% is spent there.
- [x] Flatten and simplify into a vector that is reused.
- [x] Flat time ranges in the edge store. Already done in `71f4dff`, see
      [the edge store plan](../archive/edge-store/README.md).

### 4. Pixel lookups

The queue is the largest step in most cases, and the small fixes only take a little
off it.

- [x] Measure how many pixels and columns a lookup visits, before changing anything.
      In most cases, 80 to 100% of the lookups are in one column. Those for magnets
      visit about two pixels, mostly the endpoints of the segment itself, and those
      for pins almost always none. So finding the pixels is what takes long.
- [x] Divide columns into rows, so that the binary search is only within one cell.
      This replaces the idea to skip it for short segments.
- [x] Skip the endpoints of the segment before intersecting it with their pixels.
- [x] One index for magnets and pins, with a flag, and one lookup per segment.
      `add_segment_candidate` reuses the pins that were found.

32-bit indices for the cells made no difference.

### 5. Many active segments

Only matters with thousands of active segments.

- [x] Measure `active/*` more reliably. The same build has one of two speeds each
      time it runs, up to 3.5% apart in total, and nearly all of that is in finding
      intersections. Pinning it to either die of the CPU makes no difference. That is
      small enough to judge this step, so the benchmark is unchanged.
- [x] Sweep: keep sums per block of 64 windings. The status is still one sorted array,
      so that searching it makes the same comparisons, and results stay the same even
      if segments can not be sorted exactly.

Dividing the active list into horizontal bands was dropped, see
[below](#not-worth-it).

The sweep is still quadratic, as every event shifts the status. Dividing that into
blocks as well would fix it, but searches it in another order, which can change
results in those rare cases.

### 6. Many paths

Deferred until there is a real use with many paths.

`boolean_op` combines paths one by one, so the first is processed again for each of
the others. For union, combining them in pairs should help. The gain is probably
modest: `paths/30` takes 4.2 times as long as `paths/10`, where linear would be about
3 times.

- It can change results, as points are rounded in another order. They should not get
  worse, since each path goes through fewer operations.
- `m_winding_opA` is only for the first path, so pairs of the others need
  `m_winding_opB` for both.
- Not as an option: callers can not tell which one they need, and both would have to be
  tested. They can already combine paths in pairs themselves.
- A single sweep over all paths would round only once, but is a much larger change, as
  the code assumes two paths.

## Results

Change of the total in cycles after step 2, compared with `4a46c5e`. All 34 results
have the same bits as before. Running the unchanged build again differs by 0.3% on
average, and by up to 2%.

| Case | Change |
|------|-------:|
| Average of the 32 older cases |  -5.8% |
| `base/polygon/many/overlap`   |  -6.7% |
| `base/cubics/many/overlap`    |  -1.8% |
| `glyphs/union_shifted`        |  -8.4% |
| `circles/equal`               | -11.2% |
| `comb/50`                     |  +1.6% |
| `small_in_large/2500`         | -20.0% |
| `active/1000`                 | -31.3% |
| `active/4000`                 | -46.5% |

The comb spends its time in steps that did not change, so its difference is
probably noise.

Change of the total in cycles for the next two steps, each compared with the commit
before it. All 34 results have the same bits as before.

| Case | Step 3 | Step 4 |
|------|-------:|-------:|
| Average of the 32 older cases | -14.6% | -11.5% |
| `base/polygon/many/overlap`   | -15.6% | -12.3% |
| `base/cubics/many/overlap`    |  -8.4% |  -9.5% |
| `glyphs/union_shifted`        |  -8.3% | -27.6% |
| `circles/equal`               | -13.0% | -10.8% |
| `comb/50`                     | -20.7% |  +0.7% |
| `small_in_large/2500`         | -19.9% | -11.9% |

The queue itself takes 20 to 48% less in step 4, except with many active segments,
where it is 6 to 12%. The totals of `active/1000` and `active/4000` are left out:
running the same build again differed by up to 10%, all of it in finding
intersections. Step 5 needs a more reliable measurement of these first.

Change of the total in cycles after step 5, compared with `e3b1da6`. All 34 results
have the same bits as before.

| Case | Change |
|------|-------:|
| Average of the 32 older cases |  -0.2% |
| `active/1000`                 | -10.2% |
| `active/4000`                 | -17.2% |

The older cases differ by about as much as noise.

## Not worth it

- **Horizontal bands for active segments**: only comparing segments in the same bands
  makes finding intersections linear. Together with step 5, that is 37% less in total
  with `active/4000` and 10% less with `small_in_large/2500`. But it takes about 100
  lines more, and is up to 4% slower with few active segments. Reconsider it if
  inputs with hundreds of active segments turn out to be common.
- **Asserts off**: 1% on average, about the same as noise. Still planned for
  [the release](../archive/release/README.md), but not for speed.
- **`-march=native`**: 4%, and not possible for a library that others distribute.
- **Link time optimization**: 5% slower on average.
- **Threads**: not before the steps above. Most cases take less than 20 ms, and
  flattening on demand changes the edge store while intersecting.
