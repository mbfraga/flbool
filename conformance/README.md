# Boolean operation cases

A library of scenarios that any 2D boolean operation library should get right,
and a checker for the results. Only `subject_flbool.cc` knows about flbool.

## What counts as correct

Libraries legitimately disagree about where a path starts, how it is split, its
direction, and whether curves stay curves. So results are never compared with an
expected *path*, only as *regions*. A point belongs to the result if the
operator says so, given whether it is in `a` and in `b`. That follows from the
input, so a case needs no hand-made expected output.

The checker sweeps over all edges of the inputs and the result, which splits the
plane into trapezoids that are fully in or out of each. Three things can be found:

- **WRONG**: a point is on the wrong side, and is further than `tolerance` from
  every input edge.
- **OPEN**: a figure of the result does not end where it starts, and has no `Z`. It
  would be closed when filling, but some part of it is missing. Counts as wrong.
- **MESSY**: the region is right, but the result has an edge further than
  `tolerance` from the outline of the true region: a seam between shapes that
  should have merged, a spur, or a leftover sliver. Slivers thinner than the
  tolerance can be a fair result of rounding, so this only fails with `--strict`.

`area` lines are derived independently of the checker (by hand or from a
formula). They test the cases and the checker: see `--self-check`.

Not covered: more than two operands, open paths as lines, how many segments a
result has, and features thinner than `tolerance`.

## Format

Plain text, one `key value` per line. `#` starts a comment line.

```
case parabola-and-rect
about Optional description
a M0 0 Q50 100 100 0 Z
b M0 25 L100 25 L100 75 L0 75 Z
fill a evenodd
tolerance 0.1
area intersection 1178.5113
```

- `a`, `b`: SVG path data, limited to absolute `M L Q C Z`, with every command
  letter written out. Repeated lines are appended. Open figures are implicitly
  closed.
- `fill a|b`: `nonzero` (default), `evenodd`, `positive` or `negative`. Winding is
  positive in a figure with a positive shoelace area.
- `tolerance`: how far a result may drift, 0.1 by default.
- `area`: one of `union`, `intersection`, `xor`, `a-b`, `b-a`, and its area.

`--variants` also runs each case with swapped operands, `b` reversed, rotated by
30 degrees, scaled by 1000, and offset. There is no need to write those by hand.

When a bug is fixed, add a case for it if it can be written as one.

## Running

```
cmake --preset conformance
cmake --build --preset conformance
ctest --preset conformance

# Draw every result to build/conformance/report.html
cmake --build --preset conformance --target conformance_report

# Or directly; --svg draws the failures
build/conformance/conformance/flbool_cases --variants --svg out conformance/cases
```

The report, or `--html FILE` when running directly, has every result on a single
page, not only the failures, and opens in any browser. It shows a dot at every
vertex and counts segments, as a curve that was left in pieces looks like a whole
one otherwise. That is not a failure, see above. Click on a drawing to zoom in.

Every operation runs in its own process, so crashes and hangs are reported like
any other failure. This needs a POSIX system. As WebAssembly there are no
processes, so a crash or a hang stops the whole run there.

## Random cases

`--random COUNT` runs random cases of the kinds that tend to be hard, such as shapes
that are almost equal. They have no expected area, but are checked like any other case.
`ctest` always runs the same ones, so try other seeds after changing an algorithm:

```
build/conformance/conformance/flbool_cases --random 20000 --seed 2
```

## Larger paths

The `scale` variant scales the tolerance along with the paths, so curves are flattened
into as many lines as before. `--enlarge N` only makes the paths larger, for files and
random cases, which finds problems that need many lines:

```
build/conformance/conformance/flbool_cases --enlarge 10 --random 300 --seed 3
```

Checking takes much longer that way, so use few cases with more than 10. Stated areas
are left out, as they are not precise enough. More cases can be messy than usual, since
details that were within the tolerance are larger too.

## Failures

To turn a failure into a case, print it with the same options, `--export`, and
`--filter` with its name. Then remove points and digits while it still fails.

## Testing another library

**From C++**: implement one function, as `subject_boost_polygon.cc` does. Throw
`Unsupported` for what the library does not claim to do.

**From anything else**: print the cases with `--export` (add `--variants` for all
of them), run them, and write the results to a file:

```
result-fill nonzero
case parabola-and-rect
union M0 0 L...
intersection M...
xor unsupported
```

`result-fill` is the rule to draw the results with, `nonzero` or `evenodd`. An
operation without a path has an empty result; a missing line is an error. Then
judge it, with the same `--variants` and `--filter` as in the export:

```
flbool_cases --variants --check results.txt conformance/cases
```
