add_executable(flbool_tester
    main.cc
    tester_svg_parser.cc
    tester_svg_parser.h
    tester_pathtraverser.h
    tester_pathtraverser.cc
)

target_link_libraries(flbool_tester
    PRIVATE
        flbool_testing
        blend2d::blend2d
        fmt::fmt
)
