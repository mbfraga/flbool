# Queries

Questions about paths that do not need a new path as the answer. Each step is separate,
and small except for the last.

Steps 1 to 3 are done, in `fl_queries.h`. Step 4 is left, until there is a real use for it.

## Steps

### 1. Would the result be empty?

```cpp
BooleanStatus has_area(paths, opts, bool *result);
```

One function answers most questions, depending on the operator:

| Question | Operator | Answer |
|----------|----------|--------|
| Do A and B overlap? | `Intersection` | has area |
| Is A inside of B?   | `AWithoutB`    | is empty |
| Are they the same?  | `Exclusion`    | is empty |

- [x] Skip stitching and writing.
- [ ] Without `m_remove_slivers`, also stop the sweep at the
      first edge. With it, the sweep has to finish, or two almost equal shapes would not
      be the same. **Left out:** it only helps with an option that is not the default, and
      the sweep takes 13% of the time on average. Not worth another way out of it.
- [x] For an intersection, first compare the bounds of both paths.
- [x] Document that shapes that only touch do not overlap.

### 2. Area and bounds

Of a path as it is drawn, without resolving it. Both are exact for quads and cubics.

- [x] Signed area. The area of a self-overlapping path is that of `boolean_op` with only
      that path, see [single path](../archive/single-path/README.md).
- [x] Bounds, from `Curve::bounds`. Control points are not part of them.

### 3. Point in path

- [x] Winding number of a point, by counting the curves to one side of it, and a function
      that applies a `WindingOperator`. No snap rounding needed.
- [x] A point on the outline is not specified, as rounding decides it anyway.

`winding_at` and `contains` read the whole path every time. For many points of the same path,
something that keeps it would be faster. The queries are not in the C API.

### 4. Where do outlines cross?

- [ ] First find out what is needed: only points, or also the curves and times? The
      magnets of the snap rounding are not the answer as they are. They include crossings
      within a path, are rounded, and are found on flattened curves.
- [ ] Only do this with a real use for it. Precise times need a step that refines them on
      the original curves.
