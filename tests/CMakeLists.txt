find_package(GTest CONFIG REQUIRED)
include(GoogleTest)

add_executable(vtrace_tests
    src/CoreSmokeTest.cpp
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
