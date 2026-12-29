# Publishing

Get flbool to where people install packages: the C++ library, and each of the bindings.
Nothing is published yet. What had to be settled in the code before a first release is
done, see [release](../archive/release/README.md).

## State

| Package | Where | State |
|---------|-------|-------|
| C and C++ | Source, with CMake | Installs, and works with `find_package`. No tags or releases |
| Python | PyPI | [Bindings](../archive/python/README.md) are done. `pip install .` builds them from source |
| TypeScript | npm | Bindings are in the branch `dev/mbf/typescript`, not merged |
| Rust | crates.io | Planned, not started |

## Steps

### 1. For all of them

- [ ] Finish the [manual validation](../manual_validation/README.md) of what changed since
      `bc2fddd`, or decide that a 0.1 does not need it.
- [ ] Check that the name `flbool` is free on PyPI, npm and crates.io.
- [ ] Decide on versions. Python reads its version from `CMakeLists.txt`, but
      `package.json` has a copy. Either all packages share one version, or a fix of one of
      the bindings needs its own.
- [ ] Changelog, and a tag for every release.
- [ ] Decide where packages are built. There is no CI in the repository. Wheels for Windows
      and macOS need those systems, or a service that has them.
- [ ] Check what the LGPL asks of each package. In Python the library is a separate file
      that can be replaced, but in npm it is a part of the JavaScript, and Rust usually
      links statically.

### 2. C++

- [ ] Tag 0.1.0 and publish the source. The packages are built from this tag.
- [ ] Try the tests on Windows and macOS.
- [ ] Package managers such as vcpkg or Conan only if someone asks.

### 3. Python

- [ ] Build wheels for Linux in a manylinux container, and check them with `auditwheel`.
- [ ] Try it on Windows and macOS, and build wheels there.
- [ ] Install the source package and every wheel in a clean environment, and run the tests.
- [ ] Upload to TestPyPI first, then to PyPI.

### 4. TypeScript

- [ ] Update `dev/mbf/typescript` to `main` and merge it.
- [ ] Remove `LICENSE`, `COPYING` and `THIRD_PARTY_LICENSES` from `bindings/typescript` in
      git. They are on `main` since `2d2c29d`, but `prepack` in the branch copies them.
- [ ] Install the result of `npm pack` in an empty project, and try it in Node.js, in a
      browser and with a bundler.
- [ ] Publish it to npm. One package works everywhere, as it is WebAssembly.

### 5. Rust

- [ ] Write the bindings. Give them their own plan before starting.
- [ ] Publish them to crates.io. Crates are built from source, so this one has to contain
      the C++ code.

Steps 3 to 5 do not depend on each other. Python is the closest to being ready.
