# flbool

A C++ library for boolean operations on 2D paths made of lines, quadratic and
cubic Béziers: union, intersection, exclusion and both differences.

- Tells if shapes overlap, are equal, or contain each other or a point, and their area
  and bounds.
- Lines and curves can be clipped with a shape, without closing them.
- Curves stay curves: they are only flattened to find intersections, and the
  pieces are stitched back together afterwards.
- Intersections are found with stable snap rounding, to be robust in degenerate
  cases such as shared edges. Points can move slightly because of it.
- Non-zero, even-odd, positive and negative winding, separately for each operand.
- Can tell which curve of the input each segment of the result comes from.
- A C++ and a C API. No dependencies, and the library needs C++20 to build.

It is at an early stage (0.1), and the API may still change.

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
pixel. For anything else, use `opts.with_pixel_tolerance(pixel_size)`.

`clip_lines` is a separate function for paths that are not areas, such as roads on a
map. It keeps the parts of them that are inside or outside of a shape.

`flbool/fl_queries.h` has functions for questions that do not need a new path as the
answer, such as whether two shapes overlap.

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
  const flbool_path paths[] = {{cmds, 5, a, 8}, {cmds, 5, b, 8}};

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

See `include/flbool/fl_boolean_op.h` for details, and
[docs/background.md](docs/background.md) for how the library came to be.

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

Presets need CMake 3.21; `CMakePresets.json` lists the options they set. The unit
tests use Blend2D and doctest, which CMake downloads if they are not
installed. The conformance cases have no dependencies.

## License

LGPLv3, see [LICENSE](LICENSE) and [COPYING](COPYING). Some code is adapted from
other projects, see [THIRD_PARTY_LICENSES](THIRD_PARTY_LICENSES).
