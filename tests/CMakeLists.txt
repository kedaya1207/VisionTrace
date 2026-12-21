find_package(GTest CONFIG REQUIRED)
include(GoogleTest)

file(GLOB_RECURSE VTRACE_TEST_HEADERS CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.hpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.h"
)
file(GLOB_RECURSE VTRACE_TEST_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp"
)

add_executable(vtrace_tests
    ${VTRACE_TEST_HEADERS}
    ${VTRACE_TEST_SOURCES}
)

set_target_properties(vtrace_tests PROPERTIES
    AUTOMOC OFF
)

target_link_libraries(vtrace_tests
    PRIVATE
        vtrace_core
        GTest::gtest_main
)

vtrace_deploy_asan_runtime(vtrace_tests)

gtest_discover_tests(vtrace_tests
    DISCOVERY_MODE PRE_TEST
)

# Exercise the real widget and MainWindow without a second application main().
find_package(Qt5 5.14 REQUIRED COMPONENTS Widgets)
add_executable(vtrace_ui_tests
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/SingleChannelTest.cpp"
    "${PROJECT_SOURCE_DIR}/app/src/ChannelSession.cpp"
    "${PROJECT_SOURCE_DIR}/app/src/MainWindow.cpp"
    "${PROJECT_SOURCE_DIR}/app/include/vtrace/app/MainWindow.hpp"
)
target_include_directories(vtrace_ui_tests PRIVATE "${PROJECT_SOURCE_DIR}/app/include")
target_link_libraries(vtrace_ui_tests PRIVATE vtrace_render GTest::gtest)
vtrace_deploy_asan_runtime(vtrace_ui_tests)
if(WIN32)
    # The app deploys the Qt runtime into the shared bin directory.
    add_dependencies(vtrace_ui_tests vision_trace)
    add_custom_command(TARGET vtrace_ui_tests POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:vtrace_ui_tests>/platforms"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<TARGET_FILE:Qt5::QOffscreenIntegrationPlugin>"
            "$<TARGET_FILE_DIR:vtrace_ui_tests>/platforms"
        VERBATIM
    )
endif()
gtest_discover_tests(vtrace_ui_tests DISCOVERY_MODE PRE_TEST PROPERTIES TIMEOUT 30)

if(WIN32 AND VTRACE_ENABLE_TRACY AND CMAKE_BUILD_TYPE STREQUAL "RelWithDebInfo")
    add_executable(vtrace_cpu_baseline EXCLUDE_FROM_ALL
        "${CMAKE_CURRENT_SOURCE_DIR}/bench/CpuBaseline.cpp"
        "${PROJECT_SOURCE_DIR}/app/src/ChannelSession.cpp"
        "${PROJECT_SOURCE_DIR}/app/src/MainWindow.cpp"
        "${PROJECT_SOURCE_DIR}/app/include/vtrace/app/MainWindow.hpp"
    )
    target_include_directories(vtrace_cpu_baseline PRIVATE "${PROJECT_SOURCE_DIR}/app/include")
    target_link_libraries(vtrace_cpu_baseline PRIVATE vtrace_render Psapi)
    add_dependencies(vtrace_cpu_baseline vision_trace)
endif()
