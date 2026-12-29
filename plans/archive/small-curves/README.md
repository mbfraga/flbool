# Small curves

Why a few curves take much longer than a few lines, and what was done about it.
Measured at `b3109ac`, before any of it.

**Done**, except for one idea, see [the end](#what-is-left).

## Summary

- 80 to 95% of the time was due to the number of lines that curves are flattened into.
  Only 1 to 7% of these lines are near a crossing.
- Half to all of the lines came from quads that touch nothing but the next quad of the
  same curve.
- Curves are now only flattened where something is close. Benchmarks with curves take 21 to
  90% less time, most of them more than 55%.
- Equal curves are only flattened once, which takes 84 to 98% less time. See
  [below](#sharing-equal-curves).
- Outlines that are almost equal gain nothing, or are up to 15% slower. See
  [below](#what-is-slower).
- WebAssembly is slower because of the generated code, not memory or settings. No flag
  helps.

## Measurements

Ryzen 9950X3D, GCC 16, `-O3`, default tolerances. Wavy outlines like those of
`flbool_bench`, with the number of curves after the slash. Times are medians.

### Lines

| Case | Quads | Flattened | Lines | Edges | Crossings | Lines near one |
|------|------:|----------:|------:|------:|----------:|---------------:|
| `quads/10`        |   56 | 27 |  898 |  935 | 8 | 22 |
| `cubics/10`       |  684 | 77 |  362 |  973 | 4 | 14 |
| `cubics/100`      | 3608 |    | 1774 | 4728 |   | 26 |
| `circles/overlap` |  128 | 10 |   60 |  178 |   |  4 |
| `circles/apart`   |      |    |   48 |      | 0 |  0 |

That is 45 lines per quad and 18 per cubic. Quads that are not flattened are at least one
edge each, which is most of the edges with cubics. An edge takes 180 to 400 ns in all steps
together.

Part of the lines that are only there because two quads touch at their shared endpoint:
52% in `quads/10`, 64% in `cubics/10`, 90% in `cubics/100`, and all in `circles/overlap`
and `circles/apart`.

### If flattening were free

With tolerances so large that nearly every curve is a single line, in µs:

| Case | Default | Minimal lines |
|------|--------:|--------------:|
| `quads/10`        |  173 | 12.8 |
| `cubics/10`       |  247 | 23.5 |
| `cubics/100`      | 1887 |  330 |
| `circles/overlap` | 31.5 |  6.0 |
| `circles/equal`   |  104 |  5.2 |
| `polygon/10`      |  6.7 |  6.7 |

So the queue, the sweep and allocations are not worth improving for this.

### WebAssembly

It takes 1.2 to 1.3 times as long as native code for wavy outlines, and about twice as long
for circles and polygons.

- **No difference (2% or less)**: `-sMALLOC=mimalloc`, emmalloc, SIMD, link time
  optimization, no exceptions, fixed memory, no bulk memory, `-O2`, and Node.js without
  stack or bounds checks.
- **Not allocations**: there are only 165 to 290 per operation, the same as natively.
- **Small operations are slower**, in ns: `std::lerp` 6.4 instead of 0.9, sorting structs of
  96 bytes 34 instead of 7.6 per element, copying one 3.2 instead of 1.3. The profile is
  flat. That these explain the whole factor is an assumption.

## What was done

1. **The depth of a cubic is computed once.** The error of the approximation is the same in
   both halves, and an eighth of the one before. The results have the same bits.
2. **Cookies have the time range of the curve**, not of a split. Same bits.
3. **Curves are only flattened where something is close.** Quads of a curve that go in the
   same direction are a *chain*. It starts as one piece from end to end, and is halved
   only where another chain is close. Other pieces are replaced by a straight line.

4. **Cubics are only approximated with quads where something is close.** Parts whose control
   points go in one direction stay cubics until they are halved, see
   [below](#cubics-on-demand).

5. **Pieces are joined again** where a single line can replace them, see
   [below](#joining-pieces).

6. **Equal curves are shared**, also if only a part of them is equal, see
   [below](#sharing-equal-curves).

"Not planned" in [the list of plans](../../README.md#not-planned) warns that a point on the true
curve can miss the pixels of the flattened lines. That does not happen here:

- Near a crossing, the lines are the same as before, and the crossing is still found
  between lines. The times where a quad is divided did not change either.
- Everything else is at least two pixel reaches away from the bounds of a piece, so no
  pixel of it can touch the line, and the line can not pass to the other side of it.
- Between paths the distance is larger, by the width of a sliver. Slivers are found by
  comparing the points of both sides, so those need all points.
- Curves of a path that share an endpoint are always close there. If they leave in
  different quadrants they can not cross, so they are only split where a point of one is
  close to the other.

## Results

Change of the total in cycles, average of two runs each. The same build twice differs by
up to 2%.

| Case | Change |
|------|-------:|
| `base/quads/few`          | -87 to -90% |
| `base/quads/many`         | -54 to -55% |
| `base/cubics/few`         | -74 to -78% |
| `base/cubics/many`, `operator` | -66 to -67% |
| `paths`                   | -60 to -74% |
| `circles/radius_1`        | -21% |
| `circles/radius_100`      | -57% |
| `circles/radius_10000`    | -80% |
| `glyphs/union_shifted`    | -32% |
| `glyphs/cut_by_band`      | -61% |
| `small_in_large`          | -76 to -80% |
| `base/polygon`            | -2 to -1% |
| `circles/equal`, `comb/50` | 0% |
| `almost_equal/cubics`     | -3% |
| `active/1000`             | +2% |
| `active/4000`             | +1 to +4% |
| `almost_equal/circles`    | **+12%** |

The TypeScript package in Node.js, in µs, next to the other libraries. The times of flbool
are with JavaScript paths on both sides, those of the others only of the operation:

| Case | Before | After | Skia | Paper.js |
|------|-------:|------:|-----:|---------:|
| `quads/10`          |  225 |   48 |  36 |   82 |
| `quads/100`         | 1060 |  187 | 280 |  522 |
| `cubics/10`         |  304 |   75 |  42 |  132 |
| `cubics/100`        | 2110 |  492 | 517 |  920 |
| `circles/overlap`   |   61 |   26 |   9 |  118 |
| `circles/equal`     |  221 |  188 |  45 |  111 |
| `text/shifted`      | 5102 | 2819 | 1570 | 8500 |
| `text/cut_by_band`  | 1754 |  707 |  414 | 3950 |
| `polygon/10`        |   13 |   13 |     |      |

### Cubics on demand

The tables above are without step 4. It ends at the same quads, so the results of all
benchmarks have the same bits, and those of the conformance runs below are the same. Change
of the total in cycles, compared with step 3:

| Case | Change |
|------|-------:|
| `circles/radius_1`, `radius_100`, `radius_10000` | -4%, -11%, -31% |
| `base/cubics/few`  | -8 to -12% |
| `base/cubics/many` | -1% |
| `paths`            | -9 to -10% |
| `small_in_large`   | -11 to -16% |
| All others         | -1 to +1% |

In WebAssembly without the JavaScript part, in µs:

| Case | Step 3 | Step 4 |
|------|-------:|-------:|
| `circles/overlap` | 24.8 | 21.0 |
| `circles/apart`   | 12.1 |  7.7 |
| `cubics/10`       | 74.8 | 63.5 |
| `cubics/100`      |  500 |  407 |

A first version was 7% slower for `circles/equal`. Its halves were filled in through
references, which made every split of a piece slower, also of quads.

### Joining pieces

Halving leaves a trail of ever smaller pieces towards everything that is close. Afterwards,
neighbors are joined if nothing else is in the area between the new line and those that it
replaces, or within the same distance as before around it. Lines are replaced one at a time,
and each is compared with the current lines of the others, so the order of everything stays
the same.

Two circles that cross twice have 16 edges instead of 59, `quads/10` has 70 instead of 137,
and `cubics/10` 92 instead of 162. Change of the total in cycles, compared with step 4, best
of four runs:

| Case | Change |
|------|-------:|
| `circles/radius_*`         | -14 to -35% |
| `circles/shifted`          | -20% |
| `circles/shifted_little`   | -36% |
| `paths`                    | -25 to -27% |
| `base/cubics/few`          | -19 to -25% |
| `base/quads/few`           | +2 to -8% |
| `glyphs/union_shifted`     | -20% |
| `small_in_large`           | -3 to -6% |
| `base/cubics/many`         | +1% |
| `circles/equal`, `almost_equal/circles` | +3% |
| `almost_equal/cubics`      | +6.5% |

Unions of two circles with a radius of 100 from JavaScript, only the operation, in µs. Most
circles do not cross where their curves meet, as `circles/overlap` does, and Skia is much
faster there than anywhere else:

| Shift | Skia | Step 4 | Step 5 |
|-------|-----:|-------:|-------:|
| 10, 3    | 33 | 62 | 40 |
| 50, 20   | 24 | 25 | 20 |
| 100, 0   | 25 | 23 | 19 |
| 100, 100 |  9 | 22 | 16 |
| 130, 30  | 21 | 20 | 17 |
| 190, 5   | 19 | 18 | 16 |

The conformance runs below have the same outcome as before. Three benchmarks have other bits:
`circles/shifted`, `circles/shifted_little` and `glyphs/union_shifted`.

### Sharing equal curves

Equal curves are close everywhere, so they were flattened completely, and only the sweep
found out that all lines are the same. Now they are compared before:

- Curves are already split at the vertices of both paths that are on them. So a stretch that
  two curves have in common is a part of its own in both, with the same ends.
- Two parts are *twins* if their control points are up to half a pixel apart, in either
  direction, and their ends round to the same pixels. Only the first one is flattened. The
  others get a copy of its edges, with their own path, curve, direction and times.
- Only curves that can have a twin are compared: both ends have to be close to another
  vertex, or on another curve, or the curve itself is split. Few are, and the search for
  vertices on a curve sees most of that anyway.
- Lines are not shared.

Native times of a union, next to those of Skia, in µs:

| Case | Before | After | Skia |
|------|-------:|------:|-----:|
| Equal circles, radius 300                   | 181 | 3.8 | 25 |
| The same, one reversed                      | 180 | 3.8 | 26 |
| The same, one with every curve divided      | 199 | 5.8 | 64 |
| Circle, and itself rotated by 90°           | 181 | 3.6 | 25 |
| Circle, and what is left without a band     | 165 | 9.4 | 34 |
| Cubic, `t` from 0 to 0.7 and from 0.3 to 1  |  34 | 7.2 | 14 |
| Cubic, and `t` from 0.3 to 0.7 of it        |  25 | 6.0 | 13 |
| Rounded rectangles with the same left side  |  43 | 9.2 | 15 |
| Wavy outline of 100 cubics, twice           | 2795 | 141 | 1607 |

Change of the total in cycles. All results of `flbool_bench` have the same bits as before:

| Case | Change |
|------|-------:|
| `circles/equal`, `circles/equal_reversed` | -98% |
| `shared/divided`         | -92% |
| `shared/part`            | -84% |
| `shared/part_reversed`   | -93% |
| All others               | -3 to +3% |

**Cost**: up to 1.3% of the total for finding out which curves can have a twin, where none
has. `circles/radius_*` spend about 2% more on it, as their arcs really have the same ends.
`small_in_large/2500` shows +2.3%, but two runs of the same build were 5% apart there.
A prototype that compared all curves took 1 to 6% more in most cases with curves.

**Correctness**: the same outcome as before in all of these, with no wrong result:

| Check | Operations | Messy |
|-------|-----------:|------:|
| `--variants --random 700`, seeds 2 to 9 | 168000 | 6 |
| `--variants --random 9000 --filter shared-curve`, seeds 11 to 22 | 360000 | 81 |

`clip_lines` relies on the order of equal segments: those of the lines come before those of
the area. Copies are not made in that order, so the queue now sorts equal segments by path.
Without that, half of a curve that is drawn twice along the outline was outside of it.

### Curves that pass by each other

Bounds of diagonal curves overlap long before the curves are close, so they were halved
until their bounds did not. Now the line through one piece is compared with the other one as
well, along with how far both can be from their lines. Change of the total in cycles, median
of 8 link orders:

| Case | Change |
|------|-------:|
| `circles/shifted_little` | -34% |
| `glyphs/union_shifted`   | -21% |
| `paths/3`, `/10`, `/30`  | -17%, -14%, -11% |
| `circles/shifted`        | -10% |
| `small_in_large/100`     | -8% |
| `circles/cut_diagonally` | -6% |
| `almost_equal/circles`   | +1.4% |
| Others                   | -6 to +1% |

- **Which line matters.** With the one through the piece that was just halved,
  `circles/cut_diagonally` takes 2.5 times as long. With both, `almost_equal/circles` takes
  6% longer, and little else is faster.
- **Random order of linking**: where code ends up in memory changes `shared/part` by up to 7%,
  so differences of a few percent between two builds say little.
- **Correctness**: the same 47 messy results in 288000 random operations as before, and none
  is wrong. Of the benchmarks, only `circles/shifted_little` has another result: the same
  outline, with another start.

### Sorting small queues

Queues with fewer than 1024 events sort indices instead of whole events, as moving events is
slow in WebAssembly. Results have the same bits.

- **WebAssembly**: -3 to -6% in 11 of 41 benchmarks, all of small shapes, such as
  `base/*/few`. Single circles take about 1% less, and `paths/10` 1.6% longer. Median of 6
  link orders.
- **Natively**: no difference, -0.2% on average, from -1.4 to +1.5%.
- **Not done**: sorting packed points, as large queues do. It is as fast in WebAssembly, but
  up to 3% slower natively.

The [strip test](#curves-that-pass-by-each-other) helps as much in WebAssembly as natively:
-37% for `circles/shifted_little`, -22% for `glyphs/union_shifted`. The exception is
`almost_equal/cubics`, which takes 4% longer.

### What is slower

- **`almost_equal/circles`**: two circles that are almost the same are close everywhere, so
  they need all lines. Halving takes longer than going over them in order. It is 0.15
  million cycles per operation, much less than other shapes gain.
- **`active/4000`**: only lines, thousands of which are active. The same build is up to 3.5%
  apart there, so whether it is more than 3% slower is not certain.

### Correctness

Compared with `b3109ac`, with `--variants`:

| Check | Operations | Before | After |
|-------|-----------:|--------|-------|
| `--random 5000`, 3 seeds | 461700 | 23 messy | the same 23 |
| 1000 times as large with the same tolerances, `--random 1800`, 2 seeds | 111900 | 89 messy | the same 89 |

None is wrong, open or an error in either. The second one was not in the repository then:
the runner scaled tolerances along with a case, so it never flattened finely. That is also
why it missed the open figures. Now it has `--enlarge` for this.

Ten of the 34 benchmark results have other bits. In an earlier version of the draft, 61800
results were compared: 17 had different segments, always as many as before, where curves
meet at a tangent.

One existing test had to change. `[stitching] joining does not move the outline` drew every
piece with 16 lines, and pieces are longer now. It takes 64, and still allows the same
distance. The furthest point is 0.005 away then, and 0.05 are allowed.

## Simpler `lerp`

Points use `a + t * (b - a)` instead of `std::lerp`, and return `b` at `t = 1`. Without
that, 9.6% of random pairs miss `b` by a rounding error, and the end of a curve could round
to another pixel than the start of the next one. That was never seen, but the check costs
next to nothing.

| Benchmarks | Change in CPU cycles |
|------------|---------------------:|
| `base/cubics`    |  -7 to -11% |
| `base/quads`     |  -4 to -8%  |
| `circles`        | -10 to -13% |
| `glyphs`         |  -6 to -18% |
| `shared/divided` | -34%        |
| `base/polygon`   |  +1 to -4%  |

14 of the 41 benchmark results have other bits. In 181000 random operations, 6000 of them
with `--enlarge 10`, none is wrong or an error, and the same 12 are messy as before.

It saves about as much in WebAssembly. With the TypeScript package in Node.js, from arrays to
arrays:

| Shape | Before | After | Change |
|-------|-------:|------:|-------:|
| `polygon/10` to `10000` |  |  | 0 to -4% |
| `quads/10`         | 34.9 µs | 32.1 µs |  -8% |
| `quads/1000`       | 2.24 ms | 2.13 ms |  -5% |
| `cubics/10`        | 53.3 µs | 48.0 µs | -10% |
| `cubics/100`       |  414 µs |  329 µs | -20% |
| `cubics/1000`      | 4.17 ms | 3.75 ms | -10% |
| `circles/overlap`  | 18.6 µs | 17.4 µs |  -6% |
| `circles/equal`    |  9.2 µs |  8.9 µs |  -4% |
| `text/shifted`     | 1.73 ms | 1.64 ms |  -5% |
| `text/cut_by_band` |  624 µs |  566 µs |  -9% |
| `comb/50`          | 9.57 ms | 9.41 ms |  -2% |

Repeating the old version varied by up to 1.5%. Why `cubics/100` gains twice as much as other
cubics is not known. The module is 318 KB instead of 333.

## What did not work

- **Adding pixels in order**, **a smaller distance between paths** and **taking turns with
  halving** do not make `almost_equal/circles` faster.
- **Halving chains near the middle in time**, instead of by the number of parts. Since step 4
  the parts can be of very different sizes, and `cubics/10` has 162 edges instead of 139. But
  it has 166 with this, so that is not the reason. `base/cubics/few` takes 2 to 4% less time,
  `circles/equal` 2% more, and the rest about the same. Results have the same bits.
- **Bounds only, for lines.** The bounds of a long diagonal line cover everything next to
  it, so curves there were flattened for nothing. Lines are now compared exactly. For a
  circle that is cut by one, that is 10 instead of 146 µs.

Not tried: intersecting curves directly, as a hint where to flatten. It is riskier, and the
number of lines is not what takes long anymore.

## What is left

- [x] Do not approximate a whole cubic with quads, only the parts that are flattened.
- [x] Fewer edges per crossing.
- [x] Find equal curves before they are flattened.
- [x] Enlarged cases in the conformance runner, with tolerances that are not scaled. That is
      `--enlarge`, and `ctest` runs some with 10 times the size.
- [x] The simpler `lerp`, see [above](#simpler-lerp).

## Won't do

- **Share curves that have the same shape, but other control points.** Tried, and at most
  angles it only helps rotated circles with a radius of up to about 5. Most benchmarks with
  circles took 1 to 2% longer. See [the measurements](../conics/README.md#step-1-measured).
- **Share curves that are more than half a pixel apart.** Those are small shifts, like the
  ones above, and large circles that are rotated by anything but multiples of 90°. Vertices
  would have to move, which changes results. [Conics](../conics/README.md) would only help
  with the rotated ones, and are probably not worth it either.
