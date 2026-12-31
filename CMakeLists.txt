cmake_minimum_required(VERSION 3.16)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED True)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    set(MYLLY_TOP_LEVEL ON)
else()
    set(MYLLY_TOP_LEVEL OFF)
endif()

if(MYLLY_TOP_LEVEL AND NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE "Debug" CACHE STRING "..." FORCE)
endif()

project(esmylly)

if(MYLLY_TOP_LEVEL AND CMAKE_INSTALL_PREFIX_INITIALIZED_TO_DEFAULT)
    set(CMAKE_INSTALL_PREFIX ${CMAKE_SOURCE_DIR}/install CACHE PATH "..." FORCE)
endif()

set(SYSTEM_SDL OFF CACHE BOOL "...")

set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})

set(CMAKE_INSTALL_BINDIR ".")
set(CMAKE_INSTALL_LIBDIR ".")

if(SYSTEM_SDL)
    find_package(SDL3 REQUIRED)
endif()

add_subdirectory(external)

add_subdirectory(src)

# The rest is for sample programs
if(NOT MYLLY_TOP_LEVEL)
    return()
endif()

add_subdirectory(tests)

if(MINGW)
    # Find MinGW runtime libraries (only tested with Arch and MSYS2)
    set(MINGW_LIB_DIRS /usr/x86_64-w64-mingw32/bin C:/msys64/mingw64/bin)
    set(CMAKE_FIND_LIBRARY_SUFFIXES .dll)
    find_library(MINGW_STDCPP_LIB NAMES libstdc++-6 HINTS ${MINGW_LIB_DIRS})
    if(MINGW_STDCPP_LIB)
        list(APPEND MINGW_RUNTIME_LIBS "${MINGW_STDCPP_LIB}")
    endif()
    find_library(MINGW_GCCSEH_LIB NAMES libgcc_s_seh-1 HINTS ${MINGW_LIB_DIRS})
    if(MINGW_GCCSEH_LIB)
        list(APPEND MINGW_RUNTIME_LIBS "${MINGW_GCCSEH_LIB}")
    endif()
    find_library(MINGW_WINPTHREAD_LIB NAMES libwinpthread-1 HINTS ${MINGW_LIB_DIRS})
    if(MINGW_WINPTHREAD_LIB)
        list(APPEND MINGW_RUNTIME_LIBS "${MINGW_WINPTHREAD_LIB}")
    endif()
endif()

if(EMSCRIPTEN)
    set(CMAKE_EXECUTABLE_SUFFIX ".html")
    add_compile_options(-sNO_DISABLE_EXCEPTION_CATCHING)
    add_link_options("SHELL:--preload-file \"${CMAKE_SOURCE_DIR}/shaders/@shaders/\""
                     "SHELL:--preload-file \"${CMAKE_SOURCE_DIR}/assets/@assets/\""
                     --shell-file=${EMSCRIPTEN_ROOT_PATH}/html/shell_minimal.html
                     -sNO_DISABLE_EXCEPTION_CATCHING
                     -sALLOW_MEMORY_GROWTH
                     -sMIN_WEBGL_VERSION=2)
endif()

foreach(SAMPLE ${SAMPLES})
    create_sample(${SAMPLE})
endforeach()

if(EMSCRIPTEN)
    foreach(SAMPLE ${SAMPLES})
        install(FILES ${CMAKE_BINARY_DIR}/${SAMPLE}.data
                      ${CMAKE_BINARY_DIR}/${SAMPLE}.html
                      ${CMAKE_BINARY_DIR}/${SAMPLE}.js
                      ${CMAKE_BINARY_DIR}/${SAMPLE}.wasm
                      DESTINATION ".")
    endforeach()
else()
    install(TARGETS ${SAMPLES} mylly box3d RUNTIME DESTINATION ".")
    if(NOT SYSTEM_SDL)
        install(TARGETS SDL3-shared RUNTIME DESTINATION ".")
    endif()
    if(MINGW)
        if(MINGW_RUNTIME_LIBS)
            install(FILES ${MINGW_RUNTIME_LIBS} DESTINATION ".")
        else()
            message(WARNING "Remember to copy MinGW runtime libraries!")
        endif()
    endif()
    install(DIRECTORY assets shaders DESTINATION ".")
endif()
