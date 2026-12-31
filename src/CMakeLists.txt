cmake_minimum_required(VERSION 3.16)

set(SOURCES camera.cc
            camera_orbit.cc
            esmylly.cc
            gui.cc
            gui_widget.cc
            gui_widgets.cc
            himmeli.cc
            model.cc
            node.cc
            os_info.cc
            path.cc
            physics.cc
            shader.cc
            shader_set.cc
            shape.cc
            skybox.cc
            text_bitmap.cc
            texture.cc)

set(HEADERS api_decl.hh
            camera.hh
            camera_orbit.hh
            font8x8_builtin.hh
            esmylly.hh
            esmylly_main.hh
            gui.hh
            himmeli.hh
            model.hh
            node.hh
            os_info.hh
            path.hh
            physics.hh
            shader.hh
            shader_set.hh
            shape.hh
            shapes.hh
            skybox.hh
            text_bitmap.hh
            texture.hh)

list(APPEND SOURCES glad/src/gles2.c)
list(APPEND HEADERS glad/include/glad/gles2.h
                    glad/include/KHR/khrplatform.h)

add_library(single_header STATIC lib_impl.cc)
set_target_properties(single_header PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_link_libraries(single_header stb tinygltf)

if(EMSCRIPTEN)
    add_library(mylly STATIC ${SOURCES} ${HEADERS})
else()
    add_library(mylly SHARED ${SOURCES} ${HEADERS})
endif()

if(WIN32)
    target_compile_definitions(mylly PRIVATE MYLLY_EXPORTS)
    set_target_properties(mylly PROPERTIES PREFIX "")
endif()

if(UNIX AND NOT EMSCRIPTEN)
    target_compile_options(mylly PRIVATE "-fvisibility=hidden")
    target_link_options(mylly PUBLIC "-Wl,--enable-new-dtags")
    set_target_properties(mylly PROPERTIES INSTALL_RPATH "\${ORIGIN}")
endif()

if(EMSCRIPTEN)
    target_compile_options(single_header PRIVATE -sNO_DISABLE_EXCEPTION_CATCHING)
    target_compile_options(mylly PRIVATE -sNO_DISABLE_EXCEPTION_CATCHING)
endif()

if(MSVC)
    target_compile_options(mylly PRIVATE /W4 /wd4251)
    target_compile_definitions(mylly PRIVATE _CRT_SECURE_NO_WARNINGS)
elseif(NOT EMSCRIPTEN)
    target_compile_options(mylly PRIVATE -Wall -Wextra -Wpedantic -Wconversion)
    # GCC gives this warning with designated initializers on C++20 but not C
    # Vulkan structs generally have sane defaults when left zero initialized
    target_compile_options(mylly PRIVATE -Wno-missing-field-initializers)
endif()

target_compile_features(mylly PUBLIC cxx_std_20)

target_compile_definitions(mylly PUBLIC GLAD_API_CALL_EXPORT
                                 PRIVATE GLAD_API_CALL_EXPORT_BUILD)

target_include_directories(mylly PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}
                                        ${CMAKE_CURRENT_SOURCE_DIR}/glad/include)

target_link_libraries(mylly SDL3::SDL3
                            glm::glm
                            box3d::box3d
                            single_header)
