# Tolerance defaults

The README says that the defaults are meant for units of about a pixel, and to use
`with_pixel_tolerance(pixel_size)` for anything else. So a pixel size of 1 should
be the same as the defaults, but it is not:

| Tolerance    | Default | `with_pixel_tolerance(1)` |
|--------------|--------:|--------------------------:|
| `flatten`    |     0.1 |                         2 |
| `simplify`   |    0.01 |                     0.005 |
| `snap_round` |    0.01 |                      0.01 |
| `split_quad` |     100 |                       100 |

`flatten` is in pixels of the snap rounding grid. `7e2889d` raised its default to
0.1, and did not change the other one.

It matters for speed. Union of two circles of radius 300, median of 1500 runs at
`59c70e9` with asserts off:

| Second circle             | Default | `with_pixel_tolerance(1)` |
|---------------------------|--------:|--------------------------:|
| Moved by 300, 300         |   70 us |                     39 us |
| Moved by 0.01             | 1080 us |                    208 us |

## Steps

- [ ] Measure the error and time for flatten tolerances from 0.1 to 2, and both
      simplify tolerances, on random curves. Accuracy is not compared yet.
- [ ] Pick one value for each, and use it in both places. Ideally the defaults are
      defined as a pixel size of 1, so that they can not differ again.
- [ ] Test that they are equal.

## Risks

- A flatten tolerance of 2 is above the rounding error of 0.5 pixels, so it may
  cost accuracy. The piece counts in `tests/stitching.t.cc` may change too.
