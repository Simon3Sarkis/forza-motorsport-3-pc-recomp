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
    src/forza3_pc_settings.cpp
    src/forza3_menu.cpp
    src/forza3_pause.cpp
    src/forza3_pause_menu.cpp
    src/forza3_frame_pacing.cpp
  src/forza3_widescreen.cpp
  src/forza3_launcher.cpp
  src/forza3_install.cpp
  src/forza3_ui_scenes.cpp
  src/forza3_keys.cpp
  src/forza3_perf_overlay.cpp
  src/forza3_prompts.cpp
    src/forza3_stall_sampler.cpp
    src/forza3_load_speed.cpp
    src/forza3_fence_wait.cpp
    src/forza3_photo.cpp
    src/forza3_call_timer.cpp
    src/forza3_menu_probe.cpp
    src/forza3_menu_mouse.cpp
    src/forza3_update.cpp
)

# Exe icon: none by default. The setup makes the game's icon from the player's own files at install time
# (forza3_install.cpp: forza3.ico next to the exe, used by the window and the shortcuts), so no game art is in
# the repo or in a release. A src/forza3.ico of your own is embedded when present; -DFORZA3_GAME_ICON=ON embeds
# the Forza emblem from your game files (tools/make_icon.py) in a local build that is never shipped.
option(FORZA3_GAME_ICON "Embed the Forza emblem from the game files as the exe icon (local builds only)" OFF)
if(WIN32)
    set(FORZA3_ICON "")
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/forza3.ico")
        set(FORZA3_ICON "${CMAKE_CURRENT_SOURCE_DIR}/src/forza3.ico")
    elseif(FORZA3_GAME_ICON AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/game/Media/UI/Textures.zip")
        # The first Python on PATH that has Pillow and NumPy (tools/make_icon.py needs both).
        set(FORZA3_ICON_PYTHON "")
        find_program(_forza3_python NAMES python python3)
        find_package(Python3 COMPONENTS Interpreter QUIET)
        foreach(_py IN ITEMS "${_forza3_python}" "${Python3_EXECUTABLE}")
            if(_py AND NOT FORZA3_ICON_PYTHON)
                execute_process(COMMAND "${_py}" -c "import PIL, numpy" RESULT_VARIABLE _rc OUTPUT_QUIET ERROR_QUIET)
                if(_rc EQUAL 0)
                    set(FORZA3_ICON_PYTHON "${_py}")
                endif()
            endif()
        endforeach()
        if(FORZA3_ICON_PYTHON)
            set(FORZA3_ICON "${CMAKE_CURRENT_BINARY_DIR}/forza3.ico")
            add_custom_command(OUTPUT "${FORZA3_ICON}"
                COMMAND "${FORZA3_ICON_PYTHON}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/make_icon.py"
                    "${CMAKE_CURRENT_SOURCE_DIR}/game" "${FORZA3_ICON}"
                DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tools/make_icon.py"
                    "${CMAKE_CURRENT_SOURCE_DIR}/game/Media/UI/Textures.zip"
                COMMENT "Making the exe icon from the game files"
                VERBATIM)
        else()
            message(STATUS "forza3: no Python 3 with Pillow and NumPy (pip install pillow numpy), building without the exe icon")
        endif()
    endif()
    if(FORZA3_ICON)
        enable_language(RC)
        file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/forza3_icon.rc.in" "MAINICON ICON \"@FORZA3_ICON@\"\n")
        configure_file("${CMAKE_CURRENT_BINARY_DIR}/forza3_icon.rc.in" "${CMAKE_CURRENT_BINARY_DIR}/forza3_icon.rc" @ONLY)
        set_source_files_properties("${CMAKE_CURRENT_BINARY_DIR}/forza3_icon.rc" PROPERTIES OBJECT_DEPENDS "${FORZA3_ICON}")
        list(APPEND FORZA3_SOURCES "${CMAKE_CURRENT_BINARY_DIR}/forza3_icon.rc" "${FORZA3_ICON}")
    endif()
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
# WinHTTP and BCrypt for GAME UPDATES (forza3_update.cpp).
if(WIN32)
    target_link_libraries(forza3 PRIVATE winhttp bcrypt)
endif()
