include(FetchContent)

FetchContent_Declare(
    glfw
    GIT_REPOSITORY https://github.com/glfw/glfw.git
    GIT_TAG        3.3.8
)
set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(glfw)

FetchContent_Declare(
    asmjit
    GIT_REPOSITORY https://github.com/asmjit/asmjit.git
    GIT_TAG        master # Blend2D usually requires a recent AsmJit commit
)
set(ASMJIT_TEST OFF CACHE BOOL "" FORCE)
FetchContent_Populate(asmjit)

set(ASMJIT_DIR ${asmjit_SOURCE_DIR} CACHE PATH "Path to AsmJit" FORCE)

FetchContent_Declare(
    blend2d
    GIT_REPOSITORY https://github.com/blend2d/blend2d.git
    GIT_TAG        master
)
set(BLEND2D_TEST OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(blend2d)

FetchContent_Declare(
    imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG        master # Or 'docking' if you want docking branch features
)
# ImGui does not use CMake natively, so we only populate the source files
FetchContent_Populate(imgui)

add_executable(tester
    main.cc
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_glfw.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp
)

target_include_directories(tester
    PRIVATE
        ${imgui_SOURCE_DIR}
        ${imgui_SOURCE_DIR}/backends
)

find_package(OpenGL REQUIRED)

target_link_libraries(tester
    PRIVATE
        flbool::flbool
        blend2d::blend2d
        glfw
        OpenGL::GL
)

# Force standard if not inherited
target_compile_features(tester PRIVATE cxx_std_20)
