find_package(spdlog CONFIG REQUIRED)
find_package(Tracy CONFIG REQUIRED)

add_library(vtrace_core STATIC
    include/vtrace/core/CoreSmoke.hpp
    src/CoreSmoke.cpp
)

set_target_properties(vtrace_core PROPERTIES
    AUTOMOC OFF
)

target_include_directories(vtrace_core
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

target_link_libraries(vtrace_core
    PUBLIC
        vtrace_build_options
        spdlog::spdlog
)

if(VTRACE_ENABLE_TRACY)
    target_link_libraries(vtrace_core
        PUBLIC
            Tracy::TracyClient
    )
    target_compile_definitions(vtrace_core
        PUBLIC
            TRACY_ENABLE
    )
else()
    # Expose Tracy headers without linking TracyClient or defining TRACY_ENABLE
    # so ZoneScoped / FrameMark compile cleanly as zero-overhead no-ops.
    get_target_property(_vtrace_tracy_includes Tracy::TracyClient INTERFACE_INCLUDE_DIRECTORIES)
    if(_vtrace_tracy_includes)
        target_include_directories(vtrace_core SYSTEM
            PUBLIC
                ${_vtrace_tracy_includes}
        )
    endif()
endif()
