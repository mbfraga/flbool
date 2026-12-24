cmake_minimum_required(VERSION 3.20)

project(flbool VERSION 0.1.0 LANGUAGES CXX)

option(FL_BUILD_TESTS "Build unit tests for the library." OFF)
option(FL_BUILD_TESTER_TOOL "Build tester tool." OFF)
option(FL_BUILD_CONFORMANCE "Build the boolean operation case runner." OFF)
option(FL_ENABLE_RUNTIME_ASSERTS
       "If enabled, FL_ASSERTS will stop the program even in release" ON)


set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(CMAKE_INSTALL_PREFIX "${CMAKE_BINARY_DIR}/install")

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
    enable_testing()
    add_subdirectory(conformance)
endif()



## TODO
## NEXT: Seet edge store todo in file
##
## - [X] Port PathGraphStorage
## - [X] Port PathGraph -- do we make this public?
## - [X] PathGraphCookieUtil (still missing backstore stuff
## - [X] EdgeBackStore
##   - [X] Level1Store generation
##   - [X] Level1Store split methods
## - [X] Port SnapRound Algorithm
## - [X] Port BooleanOps Algorithm
## - [X] isIncOut

## - [X] Figure out public API users can use to pass paths

## - [X] Tester utils to render results
## - [X] Add some way of visualizing this shit?

## - [X] I made modifications to stablesnapround, but now intersections are not joining correctly
## - [X] Unit tests Base
## - [ ] Benchmarks Base

## - [ ] Validate all files via initial pass
## - [ ] Improve README.md
## - [ ] Define more CASES.md
## - [ ] Unit tests (fireloom-level coverage)
## - [ ] Benchmarks (some interesting ones)

## - [ ] stable_snap_round_cc uses std::set (only in the disabled Bentley-Ottmann sweep)
## - [X] path_graph.cc uses std::map

## - [ ] Would be cool to have notation to write tests in (CASES.md)
## - [ ] Arcs? They really feel sorta pointless

## - [ ] Better stitching
## - [ ] Better Error Handling
## - [ ] Calculate monotonic quad to monotonic quad intersections without flattening (requires more refactoring)


