# Python bindings

A package on top of the [C API](../c-api/README.md), in `bindings/python`.

## Decisions

- **In this repository**, as there is no stable ABI before 1.0. A change of the C API and
  of its bindings is one commit.
- **`ctypes`**, so nothing has to be compiled for each version of Python, and one wheel per
  platform is enough. The layout of the structs is not checked by a compiler. Instead,
  a test compares them, constants and function names with `flbool.h`.
- **The library is part of the package.** It never loads one of the system, which could
  have another ABI.
- **`pyproject.toml` is in the root**, so that source packages can contain the C++ code.
- **NumPy is optional.** Paths are `array.array`, which it can use without a copy.
- `flbool.h` stays the only interface. Python has no operators such as `a | b`, or
  functions such as `union`, until someone misses them.

## Not done

- [ ] Publish it. Wheels for Linux need to be built in a manylinux container, and
      `auditwheel` to check them.
- [ ] Try it on Windows and macOS.
