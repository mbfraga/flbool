<p align="center">
  <img src="docs/logo.svg" alt="flbool logo" width="160">
</p>

# flbool

A C++ library for boolean operations on 2D paths made of lines, quadratic and
cubic Béziers, and conics: union, intersection, exclusion and both differences.

- Tells if shapes overlap, are equal, or contain each other or a point, and their area
  and bounds.
- Lines and curves can be clipped with a shape, without closing them.
- Circles and ellipses can be exact, as conics.
- Curves stay curves: they are only flattened to find intersections, and the
  pieces are stitched back together afterwards.
- Intersections are found with stable snap rounding, to be robust in degenerate
  cases such as shared edges. Points can move slightly because of it.
- Non-zero, even-odd, positive and negative winding, separately for each operand.
- Can tell which curve of the input each segment of the result comes from.
- A C++, a C and a Python API. No dependencies, and the library needs C++20 to build.

It is at an early stage (0.1), and the API may still change.

## What it is for

flbool is made for drawing: vector editors, fonts, icons, maps, and anything else that
ends up as pixels. It aims for results that look right, keep their curves, and are fast
to compute, not for mathematically exact ones.

- **Results are approximate.** Intersections are found on a grid, by default of 0.01 units.
  Corners are then moved back onto the original curves, but not where that is unclear.
  With random curves, 99% of the outline was within about 0.01 units of the exact one,
  which nobody sees if a unit is about a pixel.
- **Robust means that difficult input works**, such as shared edges, equal shapes, or many
  crossings in one place. It does not mean that every result is proven to be correct.
- **Tiny details can get lost.** Thin slivers between two paths are removed by default,
  even if they are real. See `m_remove_slivers`.
- **Errors can add up**, as every operation is approximate. Keep the original shapes,
  instead of applying many operations to the result of the last one. Parts that barely
  touch may also become one figure instead of two, or the opposite.

A smaller grid is more precise, but still not exact. If you need exact results, such as
for geometric proofs, or CAD where every thin gap matters, use a library with exact
arithmetic, such as CGAL.

## On LLMs

The original code pre-dates usable LLMs. But in the last stretch I have used LLMs heavily
to help me with tests, optimization and documentation. All core code was checked line by
line.

## Example

flbool has no path type of its own. Implement `IPathSource` to pass your paths,
and `IPathSink` to receive the result:

```cpp
#include <flbool/fl_boolean_op.h>

#include <iostream>

struct Rect : flbool::IPathSource {
  double x, y, size;
  Rect(double x, double y, double size) : x(x), y(y), size(size) {}

  void stream_to(flbool::IPathSink &sink) const override {
    sink.move_to(x, y);
    sink.line_to(x + size, y);
    sink.line_to(x + size, y + size);
    sink.line_to(x, y + size);
    sink.close();
  }
};

// Writes SVG path data
struct SvgSink : flbool::IPathSink {
  void move_to(double x, double y) override {
    std::cout << "M" << x << " " << y << " ";
  }
  void line_to(double x, double y) override {
    std::cout << "L" << x << " " << y << " ";
  }
  void quad_to(double cx, double cy, double x, double y) override {
    std::cout << "Q" << cx << " " << cy << " " << x << " " << y << " ";
  }
  void cubic_to(double c0x, double c0y, double c1x, double c1y, double x,
                double y) override {
    std::cout << "C" << c0x << " " << c0y << " " << c1x << " " << c1y << " "
              << x << " " << y << " ";
  }
  void conic_to(double, double, double, double, double) override {
    // Only called if the input has conics, which SVG does not support
  }
  void close() override { std::cout << "Z "; }
};

int main() {
  Rect a(0, 0, 20);
  Rect b(10, 10, 20);
  SvgSink sink;

  flbool::BooleanOptions opts;
  opts.m_operator = flbool::BooleanOperator::Intersection;
  const auto status = flbool::boolean_op({&a, &b}, opts, &sink);
  return status == flbool::BooleanStatus::Ok ? 0 : 1;
}
```

`boolean_op` returns `BooleanStatus::Ok` on success. If the sink is null, or a
tolerance or coordinate is not valid, it returns which of them it was, without
writing anything. The default tolerances are meant for units of about a
pixel. For anything else, see [Small shapes and other units](#small-shapes-and-other-units).

`clip_lines` is a separate function for paths that are not areas, such as roads on a
map. It keeps the parts of them that are inside or outside of a shape.

`flbool/fl_queries.h` has functions for questions that do not need a new path as the
answer, such as whether two shapes overlap.

### Small shapes and other units

The grid has the same size however large the shapes are, so the defaults are too coarse
for shapes of only a few units. With random curved shapes about 3 units large, a tenth of
the crossings were off, by up to 0.6 units. With `with_pixel_tolerance(1.0 / 64)`, none
were.

If a unit is not about a pixel, pass the size of a pixel in your units. To get the same
relative precision at any size, make the tolerance follow the shapes instead:

```cpp
// `size` is the larger side of the bounds of all operands, and must not be 0.
// Same relative precision as shapes of 200 units with the defaults
opts = opts.with_pixel_tolerance(size / 200);
```

- Scaling the shapes up and the result back down is not needed, as it does the same.
- A finer grid costs little for ordinary shapes, but more where outlines almost overlap.
- Slivers are removed relative to the tolerance too, so a smaller one keeps thin strips
  that would be removed otherwise.
- Use one tolerance for a whole drawing if its results are combined again later.
  Otherwise, each result is rounded to a different grid.

### From C

`flbool/flbool.h` has all of this for C and other languages, with arrays instead of
sources and sinks:

```c
#include <flbool/flbool.h>

#include <stdio.h>

int main(void) {
  const uint8_t cmds[] = {FLBOOL_MOVE_TO, FLBOOL_LINE_TO, FLBOOL_LINE_TO,
                          FLBOOL_LINE_TO, FLBOOL_CLOSE};
  const double a[] = {0, 0, 20, 0, 20, 20, 0, 20};
  const double b[] = {10, 10, 30, 10, 30, 30, 10, 30};
  const flbool_path paths[] = {{cmds, 5, a, 8, NULL, 0},
                               {cmds, 5, b, 8, NULL, 0}};

  flbool_options opts;
  flbool_options_init(&opts, sizeof(opts));
  opts.op = FLBOOL_INTERSECTION;

  flbool_result *result;
  if (flbool_boolean_op(paths, 2, &opts, &result) != FLBOOL_OK) {
    return 1;
  }
  const flbool_path path = flbool_result_path(result);
  printf("%zu commands\n", path.cmd_count);
  flbool_result_free(result);
  return 0;
}
```

The library needs the C++ runtime. A C compiler does not link it by itself, so with
the static library and GCC on Linux: `cc app.c -lflbool -lstdc++ -lm`. A shared
library already refers to it, so `-lflbool` is enough.

### From Python

```sh
pip install .
```

```python
import flbool

a = flbool.Path.polygon([(0, 0), (20, 0), (20, 20), (0, 20)])
b = flbool.Path.polygon([(10, 10), (30, 10), (30, 30), (10, 30)])
print(flbool.boolean_op([a, b], flbool.Operator.INTERSECTION))
```

See [bindings/python](bindings/python/README.md).

See `include/flbool/fl_boolean_op.h` for details, and
[docs/background.md](docs/background.md) for how the library came to be.

## Bindings

Bindings for other languages are welcome in this repository, in `bindings/<language>`.
There is no stable ABI before version 1.0, so this way a change of the C API and of
everything that uses it can be one commit. They should:

- Only use the C API, `flbool/flbool.h`.
- Come with tests, which also check that constants and structs match `flbool.h` if they
  are copied by hand.
- Feel natural in their language, but leave the geometry to the library.

The C API takes and returns paths as arrays. It has no sources and sinks as in C++, since
a call for every segment is slow from many languages. For bindings, this means:

| Limitation | What could be done |
| --- | --- |
| Paths of another type have to be converted to arrays | Bindings can have their own sources and sinks, which fill and read the arrays. In compiled languages such as Rust, this should cost little compared to the operation |
| The result belongs to the library until it is freed, so most bindings copy it | Languages that can control lifetimes, such as Rust, can borrow it instead |
| Sources of the segments are always stored, even if nobody reads them | An option to leave them out |
| Tolerances have to be scaled by hand for another pixel size | A C function that does the same as `with_pixel_tolerance` |
| No streaming | Callbacks in the C API, if there is a real use where the arrays are too slow. They need a way to stop on errors, as exceptions and panics must not pass through the library |

**Planed bindings**

- rust
- typescript

## Using it

With CMake, either add the source to your project:

```cmake
add_subdirectory(flbool)
target_link_libraries(app PRIVATE flbool::flbool)
```

or install it, and use `find_package(flbool)` with the same target:

```sh
cmake -S . -B build/release -DCMAKE_INSTALL_PREFIX=/path/to/prefix
cmake --build build/release
cmake --install build/release
```

| Option | Default | |
| --- | --- | --- |
| `BUILD_SHARED_LIBS` | `OFF` | Builds a shared library, which most bindings for other languages need |
| `FL_ENABLE_RUNTIME_ASSERTS` | `OFF` | A failed assert stops the program, also in release builds. Debug builds always do this, and the presets turn it on |
| `FL_BUILD_TESTS` | `OFF` | Unit tests and benchmarks |
| `FL_BUILD_CONFORMANCE` | `OFF` | Boolean operation cases, see [conformance](conformance/README.md) |
| `FL_BUILD_TESTER_TOOL` | `OFF` | Draws a few examples to PNG files |

### WebAssembly

flbool compiles with [Emscripten](https://emscripten.org), as a static library:

```sh
emcmake cmake -S . -B build/wasm -DCMAKE_CXX_FLAGS=-fwasm-exceptions
cmake --build build/wasm
```

- Use `-fwasm-exceptions` for everything that is linked together, as Emscripten disables
  exceptions by default.
- Link the program with `-sALLOW_MEMORY_GROWTH`, as large paths can need more than the
  16 MB it has otherwise.

Without both, the program aborts if memory runs out, instead of getting
`FLBOOL_OUT_OF_MEMORY`.

There are no JavaScript bindings yet.

## Testing

```sh
cmake --preset tests
cmake --build --preset tests
ctest --preset tests
```

Benchmarks are a separate program. They count CPU cycles if possible, which still
depend on the machine, so save them before a change, and compare after it:

```sh
build/tests/tests/flbool_bench --save build/before.tsv
build/tests/tests/flbool_bench --compare build/before.tsv
```

Comparing also shows which benchmarks have another result than before.

On x86-64, also run the `tests-fma` preset after changing how points are compared or
sorted. It lets the compiler use fused multiply-adds, which round differently.

The `tests-wasm` preset runs the same tests as WebAssembly, in Node.js. Only configuring
it is different: `emcmake cmake --preset tests-wasm`.

Presets need CMake 3.21; `CMakePresets.json` lists the options they set. The unit
tests use Blend2D and doctest, which CMake downloads if they are not
installed. The conformance cases have no dependencies.

## License

LGPLv3, see [LICENSE](LICENSE) and [COPYING](COPYING). Some code is adapted from
other projects, see [THIRD_PARTY_LICENSES](THIRD_PARTY_LICENSES).
