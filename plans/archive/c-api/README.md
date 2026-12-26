# C API

For other languages, and for C. Bindings themselves are not part of this.

Includes the sources of [source tracking](../source-tracking/README.md).

## Design

Arrays instead of callbacks. A callback per segment is slow and awkward from languages
such as Python, while all of them can pass arrays. It also gives C a path type, which the
C++ API does not have.

```c
typedef struct {
  const uint8_t *cmds;    /* FLBOOL_MOVE_TO, LINE_TO, QUAD_TO, CUBIC_TO, CLOSE */
  size_t cmd_count;
  const double *coords;   /* x and y: 1, 1, 2, 3 and 0 points per command */
  size_t coord_count;
} flbool_path;

void flbool_options_init(flbool_options *opts, size_t size);
flbool_status flbool_boolean_op(const flbool_path *paths, size_t path_count,
                                const flbool_options *opts, flbool_result **result);

flbool_path flbool_result_path(const flbool_result *result);
void flbool_result_free(flbool_result *result);
```

- The result is opaque, so sources can be read with another function.
- No exception may leave the library. Running out of memory needs a status, which C++
  does not have. So does a malformed path: an unknown command, or too few coordinates.
- `flbool_options` starts with its size, so that options can be added without breaking
  programs that were built before.
- Enums have fixed values, checked against the C++ ones with `static_assert`.

## Steps

- [x] `include/flbool/flbool.h`, valid C99, and `src/fl_c_api.cc` on top of the public C++
      API only. Part of the same library, not an option.
- [x] A test written in C, so that the header is really compiled as C.
- [x] Test that errors are reported, and that nothing leaks.
- [x] Shared library: try `BUILD_SHARED_LIBS=ON`, set `SOVERSION`, and hide symbols that
      are not public. Most bindings load a shared library.
- [x] Link from C without a C++ compiler. That needs the C++ runtime, so write down how,
      and consider a pkg-config file.
- [x] Call it from Python with `ctypes` once, as a check of the design.
- [x] Example in the README.

## Decisions

- **No stable ABI before 1.0**, and the header says so. `SOVERSION` is 0.1.
- `flbool_options_init` takes the size. Otherwise a newer library would write past the end
  of the options of a program that was built before.
- `flbool_result_sources` has one source per command, -1 for moves and closes.
- `coord_count` has to match the commands exactly, not only be large enough.
- **No pkg-config file.** The C++ runtime has another name on each system, so the README
  only says what to link with GCC on Linux.
- Symbols are not hidden if `FL_BUILD_TESTS` is on, as the unit tests need private ones.
  Checked by hand instead: a shared library with the conformance cases, the C test linked
  with only a C compiler (static and shared), and Python with `ctypes`.
- Not tried on Windows or macOS.
