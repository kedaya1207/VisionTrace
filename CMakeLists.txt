cmake_minimum_required(VERSION 3.21)

project(VisionTrace VERSION 0.1.0 LANGUAGES CXX)

option(VTRACE_ENABLE_ASAN "Enable MSVC AddressSanitizer (/fsanitize=address)" OFF)
option(VTRACE_ENABLE_TRACY "Enable Tracy Profiler instrumentation (TRACY_ENABLE)" OFF)
option(VTRACE_BUILD_TESTS "Build VisionTrace unit tests" ON)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)

# Place all runtime artifacts in a predictable directory per preset
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")

# ------------------------------------------------------------------------------
# Common target-based compiler & linker options
# ------------------------------------------------------------------------------
add_library(vtrace_build_options INTERFACE)
target_compile_features(vtrace_build_options INTERFACE cxx_std_17)

if(MSVC)
    target_compile_options(vtrace_build_options INTERFACE
        /W4
        /utf-8
        /Zc:__cplusplus
        /permissive-
    )
    target_compile_definitions(vtrace_build_options INTERFACE
        WIN32_LEAN_AND_MEAN
        NOMINMAX
    )

    if(VTRACE_ENABLE_ASAN)
        # /RTC1 (and other /RTC* checks) are incompatible with /fsanitize=address on MSVC.
        foreach(_flag_var
            CMAKE_CXX_FLAGS
            CMAKE_CXX_FLAGS_DEBUG
            CMAKE_C_FLAGS
            CMAKE_C_FLAGS_DEBUG
        )
            if(DEFINED ${_flag_var})
                string(REGEX REPLACE "[-/]RTC[1csu]*" "" ${_flag_var} "${${_flag_var}}")
            endif()
        endforeach()

        # Disable incremental linking to avoid ASan linker warnings/conflicts.
        foreach(_link_var
            CMAKE_EXE_LINKER_FLAGS
            CMAKE_EXE_LINKER_FLAGS_DEBUG
            CMAKE_SHARED_LINKER_FLAGS
            CMAKE_SHARED_LINKER_FLAGS_DEBUG
            CMAKE_MODULE_LINKER_FLAGS
            CMAKE_MODULE_LINKER_FLAGS_DEBUG
        )
            if(DEFINED ${_link_var})
                string(REGEX REPLACE "[-/]INCREMENTAL(:YES)?" "/INCREMENTAL:NO" ${_link_var} "${${_link_var}}")
            endif()
        endforeach()

        target_compile_options(vtrace_build_options INTERFACE
            /fsanitize=address
            /Zi
        )
        target_link_options(vtrace_build_options INTERFACE
            /INCREMENTAL:NO
        )
    endif()
else()
    target_compile_options(vtrace_build_options INTERFACE
        -Wall
        -Wextra
        -Wpedantic
    )
endif()

# Helper to copy MSVC ASan runtime DLL(s) next to an executable target
function(vtrace_deploy_asan_runtime target_name)
    if(MSVC AND VTRACE_ENABLE_ASAN)
        get_filename_component(_msvc_bin_dir "${CMAKE_CXX_COMPILER}" DIRECTORY)
        foreach(_asan_dll
            "clang_rt.asan_dbg_dynamic-x86_64.dll"
            "clang_rt.asan_dynamic-x86_64.dll"
        )
            if(EXISTS "${_msvc_bin_dir}/${_asan_dll}")
                add_custom_command(TARGET ${target_name} POST_BUILD
                    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                        "${_msvc_bin_dir}/${_asan_dll}"
                        "$<TARGET_FILE_DIR:${target_name}>"
                    COMMENT "Copying MSVC ASan runtime ${_asan_dll} for ${target_name}"
                )
            endif()
        endforeach()
    endif()
endfunction()

# ------------------------------------------------------------------------------
# Subdirectories (strict physical layering)
# ------------------------------------------------------------------------------
add_subdirectory(core)
add_subdirectory(render)
add_subdirectory(app)

if(VTRACE_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
