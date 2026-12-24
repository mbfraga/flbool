include (FetchContent)

FetchContent_Declare(
    doctest
    GIT_REPOSITORY https://github.com/doctest/doctest.git
    GIT_TAG        v2.4.11 # Using a stable release tag
)
FetchContent_MakeAvailable(doctest)

set(FLBOOL_TEST_SOURCES
    test_main.cc
    test_bezier.cc
    test_boolean_op.cc
)

add_executable(flbool_tests ${FLBOOL_TEST_SOURCES})

target_link_libraries(flbool_tests 
    PRIVATE 
        flbool::flbool 
        doctest::doctest
)

include(${doctest_SOURCE_DIR}/scripts/cmake/doctest.cmake)
doctest_discover_tests(flbool_tests)
