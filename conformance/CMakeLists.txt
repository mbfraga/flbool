cmake_minimum_required(VERSION 3.20)

# Knows nothing about flbool, and has no dependencies
add_library(boolcases STATIC
    boolcases.h
    format.cc
    report.cc
    runner.cc
    verify.cc
)
target_include_directories(boolcases PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_features(boolcases PUBLIC cxx_std_20)

add_executable(flbool_cases subject_flbool.cc)
target_link_libraries(flbool_cases PRIVATE boolcases flbool::flbool)

set(CASES_DIR ${CMAKE_CURRENT_SOURCE_DIR}/cases)
add_test(NAME cases_self_check
         COMMAND flbool_cases --self-check --variants ${CASES_DIR})
add_test(NAME cases_flbool COMMAND flbool_cases --variants ${CASES_DIR})

# A second, unrelated library. Shows that the cases are not tailored to flbool.
find_path(BOOST_POLYGON_INCLUDE_DIR boost/polygon/polygon.hpp)
if (BOOST_POLYGON_INCLUDE_DIR)
    add_executable(boost_polygon_cases subject_boost_polygon.cc)
    target_include_directories(boost_polygon_cases SYSTEM
        PRIVATE ${BOOST_POLYGON_INCLUDE_DIR})
    target_link_libraries(boost_polygon_cases PRIVATE boolcases)
endif()
