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
