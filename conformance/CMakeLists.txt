# Knows nothing about flbool, and has no dependencies
add_library(boolcases STATIC
    boolcases.h
    format.cc
    random.cc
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
# Notches at the corners of a piece are only MESSY, so they need --strict
add_test(NAME cases_cut_pieces
         COMMAND flbool_cases --variants --strict ${CASES_DIR}/cut_pieces.cases)
add_test(NAME cases_random COMMAND flbool_cases --random 900)
# Curves are flattened into more lines if only the paths are larger. With this
# seed, the random ones had open figures before `b3109ac`.
add_test(NAME cases_enlarged COMMAND flbool_cases --enlarge 10 ${CASES_DIR})
add_test(NAME cases_random_enlarged
         COMMAND flbool_cases --enlarge 10 --random 500 --seed 2
                 --filter grid-curves)

# Fails if a case fails, but the page is written either way
set(REPORT_FILE ${PROJECT_BINARY_DIR}/report.html)
add_custom_target(conformance_report
    COMMAND flbool_cases --html ${REPORT_FILE} ${CASES_DIR}
    COMMENT "Drawing the results to ${REPORT_FILE}"
    USES_TERMINAL
    VERBATIM
)

# A second, unrelated library. Shows that the cases are not tailored to flbool.
find_path(BOOST_POLYGON_INCLUDE_DIR boost/polygon/polygon.hpp)
if (BOOST_POLYGON_INCLUDE_DIR)
    add_executable(boost_polygon_cases subject_boost_polygon.cc)
    target_include_directories(boost_polygon_cases SYSTEM
        PRIVATE ${BOOST_POLYGON_INCLUDE_DIR})
    target_link_libraries(boost_polygon_cases PRIVATE boolcases)
endif()
