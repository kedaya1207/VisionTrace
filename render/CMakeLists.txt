find_package(Qt5 5.14 REQUIRED COMPONENTS Widgets Gui)

file(GLOB_RECURSE VTRACE_RENDER_HEADERS CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/include/*.hpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/include/*.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.hpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.h"
)
file(GLOB_RECURSE VTRACE_RENDER_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp"
)

add_library(vtrace_render STATIC
    ${VTRACE_RENDER_HEADERS}
    ${VTRACE_RENDER_SOURCES}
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
