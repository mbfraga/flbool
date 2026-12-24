cmake_minimum_required(VERSION 3.20)

include("${CMAKE_SOURCE_DIR}/cmake/FetchDependencies.cmake")

add_executable(test_flbool
    main.cc
    boolean_op_winding.t.cc
    boolean_ops_bench.t.cc
    edge_store.t.cc
    path_graph.t.cc
    simple_boolean_ops.t.cc
    snap_round_pixels.t.cc
    snap_round_segments.t.cc
    stitching.t.cc
    edge_sweep_event.t.cc
)

target_link_libraries(test_flbool
    PRIVATE
        flbool_testing
        flbool_tester_common
        blend2d::blend2d
        doctest::doctest
        nanobench::nanobench
)

