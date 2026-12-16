# forza3 - ReXGlue Recompiled Project (Forza Motorsport 3, Xbox 360)
#
# SDK boilerplate lives in generated/rexglue.cmake.

cmake_minimum_required(VERSION 3.25)
project(forza3 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Default to the SDK submodule; pass -DREXSDK_DIR=... to use another checkout.
if(NOT REXSDK_DIR AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/rexglue-sdk/CMakeLists.txt")
    set(REXSDK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/rexglue-sdk" CACHE PATH "Path to rexglue-sdk source tree")
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/generated/rexglue.cmake")
    include(generated/rexglue.cmake)
else()
    # Fresh clone: codegen hasn't run yet. Configure only the SDK so the
    # `rexglue` tool can be built; reconfigure after `rexglue codegen`.
    if(NOT REXSDK_DIR)
        message(FATAL_ERROR "generated/rexglue.cmake is missing and REXSDK_DIR is not set. "
            "Initialize the SDK submodule (git submodule update --init --recursive) "
            "or pass -DREXSDK_DIR=<path to rexglue-sdk>.")
    endif()
    add_subdirectory("${REXSDK_DIR}" rexglue-sdk)
    message(STATUS "generated/rexglue.cmake not found: configured the SDK only. "
        "Build the rexglue target, run codegen, then reconfigure.")
    return()
endif()

set(FORZA3_SOURCES
    src/main.cpp
    src/forza3_devices.cpp
    src/forza3_disc2.cpp
    src/forza3_debug.cpp
    src/forza3_shader_prep.cpp
)

# Exe/window icon: the game's cover art, so it is not committed. Drop your own src/forza3.ico in place.
if(WIN32 AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/forza3.ico")
    enable_language(RC)
    list(APPEND FORZA3_SOURCES src/forza3.rc)
endif()

if(WIN32)
    add_executable(forza3 WIN32 ${FORZA3_SOURCES})
else()
    add_executable(forza3 ${FORZA3_SOURCES})
endif()

# Since SDK 0.10 the Xenos GPU emulation is a runtime-loaded plugin; this stages
# rexgpu-xenos next to the exe (the runtime config selects it via gpu_plugin).
rexglue_setup_target(forza3 GPU_PLUGINS xenos)
# renderdoc_app.h, for the renderdoc_capture testing command (src/forza3_debug.cpp).
target_include_directories(forza3 PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/third_party/rexglue-sdk/thirdparty/renderdoc)

# The SDK writes librexruntime into its own out/<platform> folder, but the host
# only looks next to itself (@loader_path / $ORIGIN). Windows stages it via
# TARGET_RUNTIME_DLLS in the SDK; do the same here for macOS and Linux.
if(NOT WIN32 AND TARGET rexruntime)
    add_custom_command(TARGET forza3 POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_FILE:rexruntime> $<TARGET_FILE_DIR:forza3>
        VERBATIM
    )
endif()

# xxHash (header only, inlined) for the shader preparation's checks.
target_include_directories(forza3 PRIVATE third_party/rexglue-sdk/thirdparty/xxHash)
