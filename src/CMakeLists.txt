include(CMakePackageConfigHelpers)

set(FLBOOL_SOURCES
    fl_bezier.cc
    fl_boolean_op.cc
    fl_c_api.cc
    fl_clip_lines.cc
    fl_curve_follower.cc
    fl_edge_store.cc
    fl_folded_curves.cc
    fl_intersector.cc
    fl_path_graph.cc
    fl_path_graph_storage.cc
    fl_path_graph_cookie_util.cc
    fl_path_graph_slivers.cc
    fl_queries.cc
    fl_stable_snap_round.cc
    fl_vertex_index.cc
)

set (FLBOOL_PRIVATE_HEADERS
    fl_assert.h
    fl_boolean_op_priv.h
    fl_bezier.h
    fl_conic.h
    fl_curve.h
    fl_curve_base_types.h
    fl_curve_follower.h
    fl_edge_store.h
    fl_edge_sweep_event.h
    fl_folded_curves.h
    fl_geometry.h
    fl_intersect_util.h
    fl_intersector.h
    fl_line_or_mono_curve.h
    fl_math.h
    fl_path_flatten.h
    fl_path_graph.h
    fl_path_graph_storage.h
    fl_path_graph_cookie_util.h
    fl_path_graph_slivers.h
    fl_path_simplify.h
    fl_radix_sort.h
    fl_snap_round_pixels.h
    fl_stable_snap_round.h
    fl_vertex_index.h
)

set (FLBOOL_PUBLIC_HEADERS
    ${PROJECT_SOURCE_DIR}/include/flbool/fl_base_types.h
    ${PROJECT_SOURCE_DIR}/include/flbool/fl_boolean_op.h
    ${PROJECT_SOURCE_DIR}/include/flbool/fl_export.h
    ${PROJECT_SOURCE_DIR}/include/flbool/fl_path_source.h
    ${PROJECT_SOURCE_DIR}/include/flbool/fl_queries.h
    ${PROJECT_SOURCE_DIR}/include/flbool/flbool.h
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

# Before 1.0, any minor version can change the ABI
set_target_properties(flbool PROPERTIES
    VERSION ${PROJECT_VERSION}
    SOVERSION ${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}
)
if (BUILD_SHARED_LIBS)
    target_compile_definitions(flbool PUBLIC FLBOOL_SHARED)
endif()
if (NOT FL_BUILD_TESTS)
    # Only export what is marked with FLBOOL_API. The unit tests need the rest.
    set_target_properties(flbool PROPERTIES
        CXX_VISIBILITY_PRESET hidden
        VISIBILITY_INLINES_HIDDEN ON
    )
endif()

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
