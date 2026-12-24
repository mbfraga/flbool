cmake_minimum_required(VERSION 3.20)

include("${CMAKE_SOURCE_DIR}/cmake/FetchDependencies.cmake")

set(TESTUTIL_SOURCES
    src/testutil_image_context.cc
    src/testutil_path_graph_utils.cc
    src/testutil_path_traverser.cc
    src/testutil_svg_parser.cc
)


set(TESTUTIL_HEADERS
    include/testutil_image_context.h
    include/testutil_path_graph_utils.h 
    include/testutil_path_traverser.h
    include/testutil_svg_parser.h
)

add_library(flbool_tester_common STATIC  ${TESTUTIL_SOURCES} ${TESTUTIL_HEADERS})

target_include_directories(flbool_tester_common
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(flbool_tester_common
    PUBLIC
        flbool_testing
        blend2d::blend2d
        fmt::fmt
)
