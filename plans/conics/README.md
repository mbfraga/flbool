# Conics

Exact circles and ellipses. The C++, C and Python APIs read and write them, and a rotated
circle is equal to itself. [The first plan](../archive/conics/README.md) has the reasons
against it, and other ways that were considered.

## Why after all

The port to Blend2D has conics, and is a caller that needs them. It also showed that the gain
is real. Union of a circle with itself, rotated, in µs on one core:

| Radius, angle | Cubics | Conics |
|---------------|-------:|-------:|
| 10, 30°   |  152 |  7.3 |
| 100, 30°  |  234 |  8.8 |
| 300, 1°   |  491 | 10.0 |
| 3000, 1°  | 1021 | 10.9 |
| 300, 0°   |  3.2 |  7.2 |

- Circles that are not equal are 10 to 18% slower as conics than as cubics
  (`conics/shifted` and `conics/shifted_little`, compared with the same `circles/`). It was 35
  to 50% before conics were [only replaced where something is close](#conics-on-demand). The
  table is from before that too.
- Paths without conics have the same results, bit by bit, and take about 1% longer, and up to
  4%. Most of that is from having another type of curve at all, even if it is not used.

## How it works

- **A `Conic` has three weights**, and the first one is always 1. So a part of it has the times
  of the whole curve, like for all other curves. The port has a single weight, and has to
  convert times wherever a curve is split. Here, only twins do (`CurvePart::to_twin`).
- **Conics are replaced by cubics to find intersections**, with the same times up to the
  tolerance. As for cubics and quads, that is only done where something is close. Nothing
  after `EdgeStore` knows about them.
- **Stitching** compares points if a conic is involved.
- **Uneven weights** are split when they are read, so such a conic comes out as several.
- **No option for conics in results.** They only have conics if the input does.

## Steps

- [x] Conics in the C++ API
- [x] C API, with a separate array for the weights. It has one for each conic, so `coords`
      still only has points.
- [x] Python, with the weights in `Path.weights`
- [ ] **TypeScript**, which is still on its own branch. It needs the new fields of
      `flbool_path` in any case, as the size changed.
- [ ] **Conformance cases**: a command for conics in the format, the checker and the random
      cases. Until then, only the unit tests cover them (`conics.t.cc`).
- [ ] A helper for SVG arcs, if someone needs it
- [x] Only replace conics by cubics where something is close

## Conics on demand

A conic stays whole if its control points go in one direction in x and y, and none of its
weights is more than 1.5 times another one. Then the same is true for its halves, and for the
cubics that replace them. All others are halved until it is, or until a cubic is close enough.
Change of the total in cycles:

| Case | Change |
|------|-------:|
| `conics/rotated_0`, `_1`, `_30`, `_45` | -53%, -47%, -37%, -41% |
| `conics/shifted`        | -27% |
| `conics/shifted_little` | -15% |
| Without conics          | -2 to +2%, 0% on average |

- **Results**: the cubics are the same as before, except for rounding, as halving a conic has
  its own formula now. All paths without conics have the same bits. Of 1.2 million random
  operations with conics, 171 had another area or number of commands, by at most 0.16 square
  units.
- **Cubics were 2 to 4% slower at first**, as both parts of a halved segment were returned as
  a `std::pair<PathCookie, PathCookie>`. So `halve_cubic` and `halve_conic` both write them
  out.
- **Splitting at the extrema** instead of halving is not better: 10% faster for rotated circles
  that are apart, 2% slower for those that cross, and the same for all others.
