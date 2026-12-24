include(CMakePackageConfigHelpers)

set(FLBOOL_SOURCES
    fl_bezier.cc
    fl_boolean_op.cc
    fl_curve_follower.cc
    fl_edge_store.cc
    fl_path_graph.cc
    fl_path_graph_storage.cc
    fl_path_graph_cookie_util.cc
    fl_path_graph_slivers.cc
    fl_stable_snap_round.cc
)

set (FLBOOL_PRIVATE_HEADERS
    fl_assert.h
    fl_boolean_op_priv.h
    fl_bezier.h
    fl_curve.h
    fl_curve_base_types.h
    fl_curve_follower.h
    fl_edge_store.h
    fl_edge_sweep_event.h
    fl_geometry.h
    fl_intersect_util.h
    fl_line_or_mono_quad.h
    fl_math.h
    fl_path_flatten.h
    fl_path_graph.h
    fl_path_graph_storage.h
    fl_path_graph_cookie_util.h
    fl_path_graph_slivers.h
    fl_path_simplify.h
    fl_snap_round_pixels.h
    fl_stable_snap_round.h
    fl_types.h
)

set (FLBOOL_PUBLIC_HEADERS
    ${PROJECT_SOURCE_DIR}/include/flbool/fl_base_types.h
    ${PROJECT_SOURCE_DIR}/include/flbool/fl_boolean_op.h
    ${PROJECT_SOURCE_DIR}/include/flbool/fl_path_source.h
)

#Force the IDE to organize the public headers into an "include" tree
source_group(TREE ${PROJECT_SOURCE_DIR} FILES ${FLBOOL_PUBLIC_HEADERS})

add_library(flbool
    ${FLBOOL_SOURCES}
    ${FLBOOL_PRIVATE_HEADERS}
    ${FLBOOL_PUBLIC_HEADERS}
)

add_library(flbool::flbool ALIAS flbool)

if (FL_ENABLE_RUNTIME_ASSERTS)
    target_compile_definitions(flbool PRIVATE FL_ENABLE_RUNTIME_ASSERTS)
    message(STATUS "Runtime assertions are ENABLED.")
else()
    message(STATUS "Runtime assertions are DISABLED.")
endif()

target_include_directories(flbool
    PUBLIC
        $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
)

install(TARGETS flbool
    EXPORT flboolTargets
    ARCHIVE DESTINATION lib
    LIBRARY DESTINATION lib
    RUNTIME DESTINATION bin
)

install(DIRECTORY "${PROJECT_SOURCE_DIR}/include/flbool/"
    DESTINATION include/flbool
)

install(FILES
    "${PROJECT_SOURCE_DIR}/LICENSE"
    "${PROJECT_SOURCE_DIR}/COPYING"
    "${PROJECT_SOURCE_DIR}/THIRD_PARTY_LICENSES"
    DESTINATION share/licenses/flbool
)

# Lets other projects use find_package(flbool). There are no dependencies to
# look up, so the exported targets can be the config file itself.
install(EXPORT flboolTargets
    FILE flboolConfig.cmake
    NAMESPACE flbool::
    DESTINATION lib/cmake/flbool
)
write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/flboolConfigVersion.cmake"
    COMPATIBILITY SameMinorVersion
)
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/flboolConfigVersion.cmake"
    DESTINATION lib/cmake/flbool
)

# Internal, gives the tests access to the private headers
add_library(flbool_testing INTERFACE)
target_link_libraries(flbool_testing INTERFACE flbool::flbool)
target_include_directories(flbool_testing INTERFACE ${CMAKE_CURRENT_SOURCE_DIR})
if (FL_ENABLE_RUNTIME_ASSERTS)
    # Has to match flbool, as the private headers use it
    target_compile_definitions(flbool_testing INTERFACE FL_ENABLE_RUNTIME_ASSERTS)
endif()
