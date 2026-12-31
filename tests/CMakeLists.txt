cmake_minimum_required(VERSION 3.16)

set(SAMPLES gltfview
            sandbox)

# Command line tools, no use on the web
if(NOT EMSCRIPTEN)
    list(APPEND SAMPLES hdri2cube)
endif()

set(SAMPLES ${SAMPLES} PARENT_SCOPE)

function(create_sample name)
    add_executable(${name} tests/${name}.cc)

    if(WIN32)
        # This only works with generated VS solutions
        # When using VS builtin cmake support you must edit CMakeSettings.json instead
        set(VSENV "ESMYLLY_DATADIR=${CMAKE_SOURCE_DIR}")
        # Only set the correct subsystem for release builds
        # This way we can easily see console output in debug builds
        set_target_properties(${name} PROPERTIES WIN32_EXECUTABLE $<CONFIG:Release>
                                                 VS_DEBUGGER_ENVIRONMENT "${VSENV}")
    endif()

    if(UNIX AND NOT EMSCRIPTEN)
        target_link_options(${name} PUBLIC "-Wl,--enable-new-dtags")
        set_target_properties(${name} PROPERTIES INSTALL_RPATH "\${ORIGIN}")
    endif()

    if(MSVC)
        target_compile_options(${name} PRIVATE /W4 /wd4251)
        target_compile_definitions(${name} PRIVATE _CRT_SECURE_NO_WARNINGS)
    elseif(NOT EMSCRIPTEN)
        target_compile_options(${name} PRIVATE -Wall -Wextra -Wpedantic -Wconversion)
        # GCC gives this warning with designated initializers on C++20 but not C
        # Vulkan structs generally have sane defaults when left zero initialized
        target_compile_options(${name} PRIVATE -Wno-missing-field-initializers)
    endif()

    target_link_libraries(${name} mylly)
endfunction()
