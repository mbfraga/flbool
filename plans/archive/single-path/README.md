# Resolve a single path

`boolean_op` writes a single path unchanged. Resolve it like any other input instead:
remove self-intersections, and apply its winding operator. Other libraries have a separate
function for this, often called "simplify".

It already works by adding an empty second path to a union, so the algorithm does not
change.

## Steps

- [x] In `boolean_op`, replace the case for one path with a union with an empty
      `RawGraph`. Always a union, as an intersection with nothing would be empty. This
      also checks the coordinates.
- [x] Tests: self-crossing curve, pentagram with both fill rules, figures in opposite
      directions with each winding operator, and resolving a result again.
- [x] Documentation: `boolean_op`, and the note in `docs/background.md`.

## Behaviour that changes

- The result can start at another point, and always has the inside on the same side.
- It is no longer free. Measured with a [prototype](../../later/README.md#one-sweep), in
  microseconds. Copying takes 1 or less:

  | Path | Time |
  |------|-----:|
  | Rectangle                  |    2 |
  | Circle                     |   10 |
  | 100 separate circles       | 1500 |
  | 100 circles that overlap   | 2600 |

  A caller that wants a copy does not need this library.

## Decisions

- **No separate function.** `boolean_op({&path}, opts, &sink)` does it. The name
  "simplify" is also taken, by `m_simplify_tolerance`.
- **Sliver removal still runs**, although it can not find any within a single path. It
  takes about 3% of the time, which is not worth another special case.
