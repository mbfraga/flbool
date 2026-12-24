# Background

Personal notes on how flbool came to be, and where it could go. What a user of the
library needs to know is in
[`fl_boolean_op.h`](../include/flbool/fl_boolean_op.h).

Originally written for fireloom_core. [This
write-up](https://gitlab.com/mbfraga/fireloom_core/-/wikis/home/code/Boolean-Ops)
goes into more detail on the journey of this algorithm and why I feel like I can
call it my own approach.

It does follow what I have found is a relatively common approach, but unfortunately
I implemented my own without looking too much at prior art. Roughly it does the
following:

1. Find all intersections
2. Split curves at intersections
3. Create graph with all curves
4. Traverse graph to create resulting path
5. Stitch graph

My main contributions are:

1. Actually implement it and make a library available
2. Restructuring stable snap round algorithm for performance
3. Interesting (novel?) approach to how curves are split and when with some
   heuristics to improve resulting details and performance
4. Graph implementation is my own, for better or worse
5. Stitching implementation and heuristics

Ok, I know...nothing ground breaking. But I think it is worth sharing.

I am no geometry guru. I very hastily ported the code and it shows. I will do
cleanup with time. I definitely want a better API.

Linesweeper may be a good candidate for what a future better approach could look
like, it seems to take a more elegant approach, but the final results for me were
mixed.

The goal of this library is to provide an easy to use boolean ops algorithm that is
fairly stable, even in degenerate cases; is easy to understand and maintain, and
performs fairly well.

## Result

The results for me have been considerably better than livarot. Similar accuracy in
most cases, much better in cases with a significant difference between small and
large details on operated shapes.

No support for arcs may be a limitation for some, but I still don't see much benefit
for arcs once shapes are clipped. It should not be hard to add in the future.

Some cases are slightly worse than what is found in figma, but they are somewhat
pathological. Namely, a path with outlines that almost overlap each other can come
out in many pieces. Between two paths this is cleaned up, see
`BooleanOptions::m_remove_slivers`.

## Performance

Seems to perform fairly well. There are quite a few transformations of data that
seem a bit unnecessary.

## Future

- It would be nice to improve numerical stability. It was a widely ignored concept
  in some areas.
- EdgeStore requires all components to be kept mutable. I don't love that but
  because of deferred curve splitting it is currently necessary.
- PathGraph pathfinding code could use some love.
- Stitching via cookies is currently a bit limited, see above.
- I want to remove unnecessary code, remove as much temporary data as possible.
- I would like to make a C api for this library.
- I would also like to allow the option to compile with blend2d in order to use its
  primitives and provide a more ergonomic API for use in blend2d.
- A single path is written unchanged. It may be better to make that a no-op, for
  performance.
- With more than two paths, there may be room for optimization if any operations can
  be performed by simply combining all secondary paths, but most common operations
  lead to incorrect (unexpected) results.
- There is definitely a better API than `boolean_op`, but for now it works well
  enough.

## Use of AI

While a lot of original ideas and code come from other implementations or myself, I
have been using AI to clean up code, fix bugs, improve performance. So far none of
the AI changes are fundamental to the core concepts of the library.
