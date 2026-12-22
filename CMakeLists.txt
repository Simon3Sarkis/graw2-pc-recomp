# graw2 - ReXGlue Recompiled Project
#
# SDK boilerplate lives in generated/rexglue.cmake.

cmake_minimum_required(VERSION 3.25)
project(graw2 LANGUAGES CXX)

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


set(GRAW2_SOURCES
    src/main.cpp
    src/graw2_shader_prep.cpp
    src/graw2_launcher.cpp
    src/graw2_hooks.cpp
    src/graw2_pc_menu.cpp
    src/graw2_pc_settings.cpp
    src/graw2_perf_overlay.cpp
    src/graw2_install.cpp
    src/graw2_mp_aim.cpp
    campaign/src/graw2_menu_mouse.cpp
    campaign/src/graw2_frame_rate.cpp
    campaign/src/graw2_menu_point.cpp
    campaign/src/graw2_view.cpp
    campaign/src/graw2_fence_wait.cpp
)
# The menu mouse is shared with the campaign program; here it hooks the front end's pad read.
set_source_files_properties(campaign/src/graw2_menu_mouse.cpp campaign/src/graw2_frame_rate.cpp
    campaign/src/graw2_menu_point.cpp campaign/src/graw2_view.cpp
    campaign/src/graw2_fence_wait.cpp PROPERTIES COMPILE_DEFINITIONS GRAW2_FRONT_END=1)

if(WIN32)
    add_executable(graw2 WIN32 ${GRAW2_SOURCES})
else()
    add_executable(graw2 ${GRAW2_SOURCES})
endif()

# Since SDK 0.10 the Xenos GPU emulation is a runtime-loaded plugin; this stages
# rexgpu-xenos next to the exe (the runtime config selects it via gpu_plugin).
rexglue_setup_target(graw2 GPU_PLUGINS xenos)
if(WIN32)
    target_link_libraries(graw2 PRIVATE dbghelp)
endif()

if(NOT WIN32 AND TARGET rexruntime)
    add_custom_command(TARGET graw2 POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_FILE:rexruntime> $<TARGET_FILE_DIR:graw2>
        VERBATIM
    )
endif()

# xxHash (header only, inlined) for the shader preparation's checks.
target_include_directories(graw2 PRIVATE ${REXSDK_DIR}/thirdparty/xxHash)

# The disc check (setup) reads supported-discs.json next to the exe.
add_custom_command(TARGET graw2 POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_CURRENT_SOURCE_DIR}/config/supported-discs.json $<TARGET_FILE_DIR:graw2>
    VERBATIM)
