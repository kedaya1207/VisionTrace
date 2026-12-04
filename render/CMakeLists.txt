find_package(Qt5 5.14 REQUIRED COMPONENTS Widgets Gui)

add_library(vtrace_render STATIC
    include/vtrace/render/GlSmokeWidget.hpp
    src/GlSmokeWidget.cpp
)

target_include_directories(vtrace_render
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

target_link_libraries(vtrace_render
    PUBLIC
        vtrace_core
        Qt5::Widgets
        Qt5::Gui
)
