cmake_minimum_required(VERSION 3.16)

if(NOT SYSTEM_SDL)
    if(NOT EMSCRIPTEN)
        set(SDL_STATIC OFF CACHE BOOL "...")
    endif()
    set(SDL_TEST OFF CACHE BOOL "...")
    set(SDL_TEST_LIBRARY OFF CACHE BOOL "...")
    add_subdirectory(SDL)
endif()

add_subdirectory(glm)

# Shared since Box3D keeps its worlds in globals
if(NOT EMSCRIPTEN)
    set(BUILD_SHARED_LIBS ON)
endif()
add_subdirectory(box3d EXCLUDE_FROM_ALL)
unset(BUILD_SHARED_LIBS)
set_target_properties(box3d PROPERTIES LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}
                                       RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})

add_library(stb INTERFACE)
target_include_directories(stb SYSTEM INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/stb)

add_library(tinygltf INTERFACE)
target_include_directories(tinygltf SYSTEM INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/tinygltf)
target_compile_definitions(tinygltf INTERFACE TINYGLTF_NO_STB_IMAGE_WRITE)
