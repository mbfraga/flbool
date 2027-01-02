# Blend2D upstream

What it would take to contribute the algorithm to [Blend2D](https://blend2d.com), as an
operation on `BLPath`. Compared with v0.21.3 (`58ca946`). There is a port in the branch
`path-boolean-conics` of a local clone, which this plan was not updated for.

flbool stays its own library. The port is an adapted copy in a branch of Blend2D, and
nothing here changes this repository. Improvements that flbool should have anyway are
in [simpler data](../archive/simpler-data/README.md) and
[performance](../archive/performance/README.md), which are both done.

The side of flbool was last checked at `ccf4867`, that of Blend2D only at the version above.
Look at both again before starting.

## Summary

- The algorithm can stay as it is, and most geometry types have an equivalent.
- The containers are the work. Blend2D has no general growable array, does not link to
  the C++ standard library by default if built as a shared library, and reports
  running out of memory.
- `src/` compiles with `-fno-exceptions -fno-rtti`, except for the C API, which is not
  ported. With `-O2` and asserts off, what is left of the C++ runtime is `new`, `delete`,
  a few `std::__throw_*` and `std::__detail::_Prime_rehash_policy`: vectors, and one hash
  map.

## Steps

### 1. Before writing code

- [ ] Ask in [their chat](https://app.element.io/#/room/#blend2d:matrix.org), where
      `CONTRIBUTING.md` sends feature suggestions. Is it wanted at all, at almost 7000
      lines, without the C API, queries and line clipping? Which API? Should slivers be
      removed by default? Say that AI was used, see
      [background](../../docs/background.md#use-of-ai). Stop here if the answer is no.
- [ ] License: Blend2D is Zlib, flbool is LGPLv3. Offer the ported code under Zlib,
      which only its author can do. `fl_bezier.*` is partly from redgeometry (MIT). Use
      the functions of Blend2D instead, or keep the notice for what is left.

### 2. Foundations

- [ ] `bl::ArenaVector<T>` in `support/arenavector_p.h`, with a test: growable, on top of
      `ArenaAllocator`, only for trivially copyable types, `append` returns `BLResult`.
      Growing leaves the old memory in the arena, so reserve where the size is known.
- [ ] `split_between` for cubics in `geometry/bezier_p.h`. Only quads have it.

These could be a first, small pull request, if upstream wants them separately.

### 3. Port

- [ ] Replace containers and geometry, see the tables below.
- [ ] Return `BLResult` from everything that allocates, and check it with
      `BL_PROPAGATE`.
- [ ] Follow their style: `noexcept`, `BL_INLINE`, `//!` comments, `snake_case`, and
      `api-build_p.h` first in every source file.

| Where | What |
|-------|------|
| `core/path.h`, `core/path.cpp` | C function and `BLPath` method, next to `bl_path_add_stroked_path` |
| `core/pathboolean.cpp`, `core/pathboolean_p.h` | The algorithm, like `pathstroke` |
| `core/pathboolean_test.cpp` | Tests |
| `CMakeLists.txt` | The new files |

### 4. API and behaviour

- [ ] Operators: `BLBooleanOp` already exists. `AND`, `OR`, `XOR`, `AND_NOT` and `NOT_AND`
      are our five. Decide what `COPY` (the result is B) does.
- [ ] Winding: `BLFillRule` is non-zero or even-odd. Leave out positive and negative.
- [ ] Two paths per call, instead of a list.
- [ ] Options: decide which tolerances to expose. `BLApproximationOptions` has flatten
      and simplify tolerances, but its flatten tolerance is not relative to a grid like
      ours.
- [ ] The result may be one of the inputs. Write to a temporary path and assign it at
      the end, which also leaves the result alone if memory runs out.
- [ ] Conics: flbool has them as well now, but [in another way](../conics/README.md) than
      the port. Decide if the port should follow.
- [ ] Errors: `BL_ERROR_INVALID_GEOMETRY` for coordinates and malformed paths,
      `BL_ERROR_INVALID_VALUE` for options.

### 5. Verify

- [ ] Port the conformance cases to `UNIT` tests.
- [ ] Compare with flbool on random inputs. `Math::lerp` rounds differently, so results
      will not have the same bits. To find real mistakes, first compare with our
      `lerp` in the port, and switch after that.
- [ ] Check if any comparison for sorting can tie. `bl::quick_sort` and `std::sort` may
      order equal elements differently, and then the results differ too.
- [ ] Build with `BLEND2D_NO_STDCXX`, and check that no C++ runtime symbols were added.
- [ ] Test running out of memory, and run with sanitizers.
- [ ] Compare the speed with `flbool_bench`.

## Containers

| flbool | Blend2D | Notes |
|--------|---------|-------|
| `std::vector` that grows | `ArenaVector`, new | `BLArray` only takes structs up to 32 bytes. `SubSegRef` has 88, `SweepEvent` 80 |
| `std::vector` of known size | One allocation in the arena | |
| `std::vector<bool>` | `ArenaBitArray` | |
| `std::unordered_multimap` | A sorted array, or `ArenaHashMap` | Only `m_first_parts`, which finds equal curves |
| `std::span` | `bl::Span` | Has no `subspan` or `first` |
| `std::variant` | Type and points | `CurveCtrl`, `Curve`, `LineOrMonoCurve` |
| `std::optional`, `std::pair` | `bool` and out parameters, or structs | |
| `std::sort`, `std::lower_bound` | `bl::quick_sort`, `bl::lower_bound` | The comparison for sorting returns an `int` |
| `IPathSource`, `IPathSink` | `BLPathView`, `PathAppender` | |

Do not use `ArenaTree` for `SweepStatus`. It can not sum windings, and `remove` relies on
a consistent order. Ours is not always, which is why `SweepStatus::find` has a fallback.

`std::set` and `std::map` are only used by the tests, the benchmark and the conformance
runner, which are not ported.

## Algorithms

Blend2D only has `lower_bound`, `insertion_sort` and `quick_sort`, in
`support/algorithm_p.h`.

| flbool | In the port |
|--------|-------------|
| `std::set_difference`, `std::unique` | One loop that merges the sorted pins and magnets, and skips duplicates |
| `std::partial_sum`, `std::exclusive_scan`, `std::iota` | Loops |
| `std::reverse` | A small helper that swaps from both ends |
| `std::upper_bound`, `std::partition_point` | `bl::lower_bound` with another predicate |
| `std::find_if`, `std::erase_if` | Loops |

## Geometry

| flbool | Blend2D | Notes |
|--------|---------|-------|
| `Point` | `BLPoint` | |
| `PointI` | None, keep ours | `BLPointI` has 32 bits, pixels need up to 1e14 |
| `Rect` | `BLBox` | `overlaps` does not reject empty boxes, `Rect::intersects` does |
| `cross_product`, `dot_product` | `Geometry::cross`, `Geometry::dot` | Same sign |
| `length_squared` of a vector | `Geometry::magnitude_squared` | Their `length_squared` is between two points |
| `epsilon_equals` | `Math::is_near` | Pass the epsilon. Their default is 1e-14, ours 1e-10 |
| `lerp` | `Math::lerp` | Rounds differently |
| `round` | None, keep ours | Has the pixel shift |
| `Bezier2`, `Bezier3` | `QuadRef`, `CubicRef` | |
| `tangent_start`, `tangent_end` | None, keep ours | `cubic_start_tangent` only skips control points that are exactly equal |
| `approximate_cubic_to_quads` | None, keep ours | `approximate_cubic_with_quads` does not tell the time of each quad, which cookies need |
