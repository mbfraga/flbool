include(FetchContent)

FetchContent_Declare(
    blend2d
    GIT_REPOSITORY https://github.com/blend2d/blend2d.git
    GIT_TAG        58ca9460b4138af6e793184682e9324e0a8053b2 # v0.21.3
    FIND_PACKAGE_ARGS NAMES blend2d
)

set(BLEND2D_NO_JIT TRUE CACHE BOOL "Build Blend2D without jit, ok for simple drawing" FORCE)
set(BLEND2D_STATIC TRUE CACHE BOOL "Build Blend2D as a static library" FORCE)

FetchContent_MakeAvailable(blend2d)


FetchContent_Declare(
    doctest
    GIT_REPOSITORY https://github.com/doctest/doctest.git
    GIT_TAG        d44d4f6e66232d716af82f00a063759e9d0e50d6 # v2.5.0
    FIND_PACKAGE_ARGS NAMES doctest
)

FetchContent_MakeAvailable(doctest)


FetchContent_Declare(
    nanobench
    GIT_REPOSITORY https://github.com/martinus/nanobench.git
    GIT_TAG        d01770493c9a1df6a3cd7134c6e753ae5b228c68 # v4.7.0
    FIND_PACKAGE_ARGS NAMES nanobench
)

FetchContent_MakeAvailable(nanobench)
