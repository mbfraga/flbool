
#V = validated-- once everything is validated, remove
#T = tested-- once everything is tested, remove

set(FLBOOL_SOURCES
    fl_bezier.cc                  #V
    fl_boolean_op.cc
    fl_edge_store.cc              #V
    fl_path_graph.cc
    fl_path_graph_storage.cc
    fl_path_graph_cookie_util.cc
    fl_stable_snap_round.cc       #V
)

set (FLBOOL_PRIVATE_HEADERS
    fl_assert.h                   #V
    fl_boolean_op_priv.h
    fl_bezier.h                   #V
    fl_curve.h                    #V
    fl_curve_base_types.h         #V
    fl_edge_store.h               #V
    fl_edge_sweep_event.h
    fl_flags.h                    #V
    fl_geometry.h                 #V
    fl_intersect_util.h           #V
    fl_line_or_mono_quad.h        #V
    fl_math.h                     #V
    fl_path_flatten.h             #V
    fl_path_graph.h
    fl_path_graph_storage.h
    fl_path_graph_cookie_util.h
    fl_path_simplify.h            #V
    fl_snap_round_pixels.h        #VT
    fl_stable_snap_round.h        #V
    fl_types.h                    #V
)

set (FLBOOL_PUBLIC_HEADERS
    ${PROJECT_SOURCE_DIR}/include/flbool/fl_base_types.h  #V
    ${PROJECT_SOURCE_DIR}/include/flbool/fl_boolean_op.h  #V
    ${PROJECT_SOURCE_DIR}/include/flbool/fl_path_source.h #V
)

#Force the IDE to organize the public headers into an "include" tree
source_group(TREE ${PROJECT_SOURCE_DIR} FILES ${FLBOOL_PUBLIC_HEADERS})

add_library(flbool
    ${FLBOOL_SOURCES}
    ${FLBOOL_PRIVATE_HEADERS}
    ${FLBOOL_PUBLIC_HEADERS}
)

if (FL_ENABLE_RUNTIME_ASSERTS)
  target_compile_definitions(flbool PUBLIC FL_ENABLE_RUNTIME_ASSERTS)
  message(STATUS "Runtime assertions are ENABLED.")
else()
  message(STATUS "Runtime assertions are DISABLED.")
endif()

target_include_directories(flbool
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/include>
    PRIVATE
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
)

install(TARGETS flbool
    EXPORT FLBoolTargets
    ARCHIVE DESTINATION lib
    LIBRARY DESTINATION lib
    RUNTIME DESTINATION bin
)

install(DIRECTORY "${CMAKE_SOURCE_DIR}/include/flbool/"
    DESTINATION include/flbool
)

# 6. Export the target for use by other CMake projects
#This creates a file that other projects can use with find_package().
#The file is configured in the top - level CMakeLists.txt(not shown here).
#The namespace(::) is a modern CMake best practice.
export(EXPORT FLBoolTargets
    FILE "${CMAKE_BINARY_DIR}/FLBoolTargets.cmake"
    NAMESPACE flbool::
)

#Internal testing interface library - exposes private headers to test targets
add_library(flbool_testing INTERFACE)
target_link_libraries(flbool_testing INTERFACE flbool::flbool)
target_include_directories(flbool_testing INTERFACE
    $<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/include>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>  # src/ for private headers
)



add_library(flbool::flbool ALIAS flbool)
