include("${PROJECT_SOURCE_DIR}/cmake/FetchDependencies.cmake")

add_executable(test_flbool
    main.cc
    boolean_op_winding.t.cc
    c_api_memory.t.cc
    clip_lines.t.cc
    conics.t.cc
    curve_follower.t.cc
    edge_store.t.cc
    path_graph.t.cc
    queries.t.cc
    radix_sort.t.cc
    shared_curves.t.cc
    simple_boolean_ops.t.cc
    single_path.t.cc
    source_tracking.t.cc
    snap_round_pixels.t.cc
    snap_round_segments.t.cc
    stitching.t.cc
    edge_sweep_event.t.cc
    vertex_index.t.cc
)

target_link_libraries(test_flbool
    PRIVATE
        flbool_testing
        flbool_tester_common
        blend2d::blend2d
        doctest::doctest
)

add_test(NAME unit_tests COMMAND test_flbool)

# Only uses the public header, and compiles it as C
enable_language(C)
add_executable(test_c_api c_api.c)
target_link_libraries(test_c_api PRIVATE flbool::flbool)
set_target_properties(test_c_api PROPERTIES
    C_STANDARD 99
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF
)
if (NOT MSVC)
    target_compile_options(test_c_api PRIVATE -Wall -Wextra -pedantic-errors)
endif()
add_test(NAME c_api COMMAND test_c_api)

add_executable(flbool_bench bench.cc)
target_link_libraries(flbool_bench PRIVATE flbool_testing doctest::doctest)
# Shares its shapes with the tests, but is not one
target_compile_definitions(flbool_bench PRIVATE DOCTEST_CONFIG_DISABLE)

# Does not check any times
add_test(NAME bench_runs COMMAND flbool_bench --once)
