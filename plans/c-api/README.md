# C API

For other languages, and for C. Bindings themselves are not part of this.

Do [source tracking](../source-tracking/README.md) first. It affects what this API looks
like, and that is harder to change later.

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

void flbool_options_init(flbool_options *opts);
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

- [ ] `include/flbool/flbool.h`, valid C99, and `src/fl_c_api.cc` on top of the public C++
      API only. Part of the same library, not an option.
- [ ] A test written in C, so that the header is really compiled as C.
- [ ] Test that errors are reported, and that nothing leaks.
- [ ] Shared library: try `BUILD_SHARED_LIBS=ON`, set `SOVERSION`, and hide symbols that
      are not public. Most bindings load a shared library.
- [ ] Link from C without a C++ compiler. That needs the C++ runtime, so write down how,
      and consider a pkg-config file.
- [ ] Call it from Python with `ctypes` once, as a check of the design.
- [ ] Example in the README.

## To decide

- When to promise a stable ABI. Suggestion: not before 1.0, and say so in the header.
