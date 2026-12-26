include("${PROJECT_SOURCE_DIR}/cmake/FetchDependencies.cmake")

add_executable(test_flbool
    main.cc
    boolean_op_winding.t.cc
    curve_follower.t.cc
    edge_store.t.cc
    path_graph.t.cc
    simple_boolean_ops.t.cc
    single_path.t.cc
    source_tracking.t.cc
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
)

add_test(NAME unit_tests COMMAND test_flbool)

add_executable(flbool_bench bench.cc)
target_link_libraries(flbool_bench PRIVATE flbool_testing doctest::doctest)
# Shares its shapes with the tests, but is not one
target_compile_definitions(flbool_bench PRIVATE DOCTEST_CONFIG_DISABLE)

# Does not check any times
add_test(NAME bench_runs COMMAND flbool_bench --once)
