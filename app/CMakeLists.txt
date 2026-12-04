add_executable(vision_trace
    src/main.cpp
)

target_link_libraries(vision_trace
    PRIVATE
        vtrace_render
)

vtrace_deploy_asan_runtime(vision_trace)

if(WIN32)
    find_package(Qt5 5.14 REQUIRED COMPONENTS Core)
    get_target_property(_vtrace_qmake_exe Qt5::qmake IMPORTED_LOCATION)
    get_filename_component(_vtrace_qt_bin_dir "${_vtrace_qmake_exe}" DIRECTORY)
    find_program(VTRACE_WINDEPLOYQT_EXECUTABLE windeployqt HINTS "${_vtrace_qt_bin_dir}")

    if(VTRACE_WINDEPLOYQT_EXECUTABLE)
        add_custom_command(TARGET vision_trace POST_BUILD
            COMMAND "${VTRACE_WINDEPLOYQT_EXECUTABLE}"
                --no-translations
                --no-system-d3d-compiler
                --no-opengl-sw
                $<$<CONFIG:Debug>:--debug>
                $<$<NOT:$<CONFIG:Debug>>:--release>
                "$<TARGET_FILE:vision_trace>"
            COMMENT "Deploying Qt5 runtime DLLs and plugins for vision_trace"
        )
    else()
        message(WARNING "windeployqt was not found near ${_vtrace_qt_bin_dir}; Qt runtime DLLs must be on PATH.")
    endif()
endif()
