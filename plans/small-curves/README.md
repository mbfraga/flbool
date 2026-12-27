# Small curves

Why a few curves take much longer than a few lines, and what was done about it.
Measured at `b3109ac`, before any of it. What is left is [at the end](#what-is-left).

## Summary

- 80 to 95% of the time was due to the number of lines that curves are flattened into.
  Only 1 to 7% of these lines are near a crossing.
- Half to all of the lines came from quads that touch nothing but the next quad of the
  same curve.
- Curves are now only flattened where something is close. Benchmarks with curves take 21 to
  90% less time, most of them more than 55%. Equal and almost equal curves gain nothing.
- Outlines that are equal or almost equal are up to 15% slower. See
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

"Not planned" in [the list of plans](../README.md#not-planned) warns that a point on the true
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

None is wrong, open or an error in either. The second one is not in the repository: the
runner scales tolerances along with a case, so it never flattens finely. That is also why
it missed the open figures.

Ten of the 34 benchmark results have other bits. In an earlier version of the draft, 61800
results were compared: 17 had different segments, always as many as before, where curves
meet at a tangent.

One existing test had to change. `[stitching] joining does not move the outline` drew every
piece with 16 lines, and pieces are longer now. It takes 64, and still allows the same
distance. The furthest point is 0.005 away then, and 0.05 are allowed.

## What did not work

- **Adding pixels in order**, **a smaller distance between paths** and **taking turns with
  halving** do not make `almost_equal/circles` faster.
- **A line instead of `std::lerp`** (`a + t * (b - a)`) saves 4 to 18%, but changes the last
  bits of results. Not done.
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
- [ ] Circles that are only shifted a little are still slower than with Skia. Their outlines
      are within the width of a sliver for longer, and all of that is flattened.
- [ ] (Less important than curves that cross) Equal curves (`circles/equal`) are still
      flattened completely. Finding them before would avoid that, also for those that are
      almost equal.
- [ ] Add enlarged cases to the conformance runner, with tolerances that are not scaled.
- [ ] Sort indices in the queue instead of whole events. Expected to help WebAssembly most,
      where copying them is slow. Not measured.
- [ ] Decide on the simpler `lerp`.
