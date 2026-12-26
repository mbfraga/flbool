cmake_minimum_required(VERSION 3.20)

project(flbool VERSION 0.1.0 LANGUAGES CXX)

option(FL_BUILD_TESTS "Build unit tests for the library." OFF)
option(FL_BUILD_TESTER_TOOL "Build tester tool." OFF)
option(FL_BUILD_CONFORMANCE "Build the boolean operation case runner." OFF)
option(FL_ENABLE_RUNTIME_ASSERTS
       "If enabled, a failed FL_ASSERT stops the program even in release" OFF)


set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Defaults that only make sense when flbool is not part of another project
if (CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
    if (CMAKE_INSTALL_PREFIX_INITIALIZED_TO_DEFAULT)
        set(CMAKE_INSTALL_PREFIX "${CMAKE_BINARY_DIR}/install"
            CACHE PATH "Install path prefix" FORCE)
    endif()

    get_property(FL_IS_MULTI_CONFIG GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
    if (NOT CMAKE_BUILD_TYPE AND NOT FL_IS_MULTI_CONFIG)
        set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
    endif()
endif()

if (FL_BUILD_TESTS OR FL_BUILD_CONFORMANCE)
    enable_testing()
endif()

add_subdirectory(src)

if (FL_BUILD_TESTS OR FL_BUILD_TESTER_TOOL)
    add_subdirectory(tools/common)
endif()

if (FL_BUILD_TESTS)
    add_subdirectory(tests)
endif()

if (FL_BUILD_TESTER_TOOL)
    add_subdirectory(tools/tester)
endif()

if (FL_BUILD_CONFORMANCE)
    add_subdirectory(conformance)
endif()

# Set by scikit-build-core, which builds the Python package
if (SKBUILD)
    add_subdirectory(bindings/python)
endif()
