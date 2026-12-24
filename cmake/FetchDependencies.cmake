include(FetchContent)

#FetchContent_Declare(
#    asmjit
#    GIT_REPOSITORY https://github.com/asmjit/asmjit.git
#    GIT_TAG        master # TODO change to specific hash
#    SOURCE_SUBDIR cmake_no_build # Should not exist in repo - hack?
#)

FetchContent_Declare(
    blend2d
    GIT_REPOSITORY https://github.com/blend2d/blend2d.git
    GIT_TAG        master # TODO change to specific hash
    FIND_PACKAGE_ARGS NAMES blend2d
)

#FetchContent_MakeAvailable(asmjit)

#set(ASMJIT_DIR "${asmjit_SOURCE_DIR}" CACHE PATH "Path to AsmJit source for Blend2D" FORCE)

set(BLEND2D_NO_JIT TRUE CACHE BOOL "Build Blend2D without jit, ok for simple drawing" FORCE)
set(BLEND2D_STATIC TRUE CACHE BOOL "Build Blend2D as a static library" FORCE)

FetchContent_MakeAvailable(blend2d)


FetchContent_Declare(
    fmt
    GIT_REPOSITORY https://github.com/fmtlib/fmt.git
    GIT_TAG        master # TODO change to specific hash
    FIND_PACKAGE_ARGS NAMES fmt
)

FetchContent_MakeAvailable(fmt)

FetchContent_Declare(
    doctest
    GIT_REPOSITORY https://github.com/doctest/doctest.git
    GIT_TAG        master # TODO change to specific hash
    FIND_PACKAGE_ARGS NAMES doctest
)

FetchContent_MakeAvailable(doctest)


FetchContent_Declare(
    nanobench
    GIT_REPOSITORY https://github.com/martinus/nanobench.git
    GIT_TAG        master # TODO change to specific hash
    FIND_PACKAGE_ARGS NAMES nanobench
)

FetchContent_MakeAvailable(nanobench)
