# Tolerance defaults

The README says that the defaults are meant for units of about a pixel, and to use
`with_pixel_tolerance(pixel_size)` for anything else. So a pixel size of 1 should
be the same as the defaults, but it was not:

| Tolerance    | Default | `with_pixel_tolerance(1)` | Now, for both |
|--------------|--------:|--------------------------:|--------------:|
| `flatten`    |     0.1 |                         2 |           0.5 |
| `simplify`   |    0.01 |                     0.005 |         0.005 |
| `snap_round` |    0.01 |                      0.01 |          0.01 |
| `split_quad` |     100 |                       100 |           100 |

`flatten` is in pixels of the snap rounding grid. `7e2889d` raised its default to
0.1, and did not change the other one.

Union of two circles of radius 300, median of 1500 runs at `3edbbe0` with asserts
off:

| Second circle     | Old default | Old `with_pixel_tolerance(1)` |    Now |
|-------------------|------------:|------------------------------:|-------:|
| Moved by 300, 300 |       79 us |                         42 us |  50 us |
| Moved by 0.01     |     1085 us |                        283 us | 499 us |

## Steps

- [x] Measure the error and time for flatten tolerances from 0.1 to 2, and both
      simplify tolerances, on random curves.
- [x] Pick one value for each, and use it in both places. `with_pixel_tolerance`
      now scales the defaults, so they can not differ again. The conformance runner
      uses it too, instead of a copy of the values.
- [x] Test that they are equal.

## Measurements

At `3edbbe0`, with slivers kept. Everything is in pixels of the snap rounding grid
(0.01 units).

- **Error** is the distance from the outline of the result to the true curves, for
  400 random pairs, union and exclusion.
- **Wrong** is how many of 100000 points, 1 pixel away from the input, are on the
  wrong side.
- **Time** is the mean of a union, for 150 pairs, best of 7 runs each.

Random quads, where simplify does not matter:

| Flatten | Mean error | 99% are below | Wrong | Time    |
|--------:|-----------:|--------------:|------:|--------:|
|     0.1 |      0.150 |          0.49 |    18 | 0.51 ms |
|    0.25 |      0.154 |          0.51 |    16 | 0.33 ms |
| **0.5** |      0.167 |          0.59 |    17 | 0.23 ms |
|       1 |      0.209 |          0.82 |   133 | 0.18 ms |
|       2 |      0.317 |          1.44 |  2121 | 0.15 ms |

Random cubics:

| Flatten | Simplify  | Mean error | 99% are below | Wrong | Time    |
|--------:|----------:|-----------:|--------------:|------:|--------:|
|     0.1 |      0.01 |      0.148 |          0.70 |    78 | 0.52 ms |
|     0.5 |      0.01 |      0.155 |          0.72 |    74 | 0.29 ms |
|     0.1 |     0.005 |      0.127 |          0.51 |    24 | 0.47 ms |
|    0.25 |     0.005 |      0.129 |          0.52 |    21 | 0.35 ms |
| **0.5** | **0.005** |      0.136 |          0.56 |    15 | 0.28 ms |
|       1 |     0.005 |      0.158 |          0.71 |    70 | 0.24 ms |
|       2 |     0.005 |      0.209 |          1.06 |   608 | 0.22 ms |

Circles, large and small cubics, circles that barely touch, and cubics that almost
overlap show the same pattern.

- A simplify tolerance of 0.005 is more accurate, and takes about as long. Only
  circles are slightly slower, by up to 6% at a flatten tolerance of 0.5.
- A flatten tolerance of 0.5 is about twice as fast as 0.1, for almost the same
  error. Above that, the error grows faster than the time shrinks.

## Side effects

- **Tips of thin shapes** close a bit earlier, where they are less than about 1.5
  pixels wide. For 300 random hairpins that are 3 pixels wide and 100 units long,
  the median loss at a tip went from 3.9 to 4.4 units, and the worst from 10.3 to
  13.3. The error of the area got smaller, from 29% to 26%. The limit of 5 units in
  `tests/stitching.t.cc` only held because of the position of that hairpin, and is
  now 10.
- The piece counts in `tests/stitching.t.cc` are still within their limits, and
  conformance results with `--variants --strict` are the same.
