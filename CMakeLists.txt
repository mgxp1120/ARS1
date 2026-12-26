cmake_minimum_required(VERSION 3.24)
project(ARS1 VERSION 0.1.0 LANGUAGES CXX)

if(NOT WIN32)
    message(FATAL_ERROR "ARS1 is a Windows-only application.")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

set(ARS1_GENERATED_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")
file(MAKE_DIRECTORY "${ARS1_GENERATED_DIR}")

# Embed the presentation shader into the executable as a compile-time string.
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/src/present.hlsl" ARS1_PRESENT_SHADER_TEXT)
configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/src/shader_resource.h.in"
    "${ARS1_GENERATED_DIR}/shader_resource.h"
    @ONLY
)

add_executable(ARS1 WIN32
    src/main.cpp
    src/capture.cpp
    src/renderer.cpp
)

# Keep every path quoted: users may build from directories containing spaces.
target_include_directories(ARS1 PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${ARS1_GENERATED_DIR}"
)

target_compile_definitions(ARS1 PRIVATE
    UNICODE
    _UNICODE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    STRICT
    _WIN32_WINNT=0x0A00
    WINVER=0x0A00
)

if(MSVC)
    target_compile_options(ARS1 PRIVATE
        /W4
        /permissive-
        /EHsc
        /utf-8
        /Zc:__cplusplus
        /Zc:preprocessor
        /MP
    )
endif()

target_link_libraries(ARS1 PRIVATE
    d3d11
    dxgi
    d3dcompiler
    windowsapp
    user32
    gdi32
    comctl32
    dwmapi
)

set_target_properties(ARS1 PROPERTIES
    OUTPUT_NAME "ARS1"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/$<CONFIG>"
)
