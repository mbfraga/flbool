add_executable(flbool_tester
    main.cc
)

target_link_libraries(flbool_tester
    PRIVATE
        flbool_tester_common
)
