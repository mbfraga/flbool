add_executable(flbool_tester
    main.cc
    tester_svg_parser.cc
    tester_svg_parser.h
)

target_link_libraries(flbool_tester
    PRIVATE
        #flbool::flbool
        blend2d::blend2d
)
