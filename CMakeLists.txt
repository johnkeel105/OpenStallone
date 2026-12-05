cmake_minimum_required(VERSION 3.20)
project(OpenStallone LANGUAGES CXX)

# Vita builds default to an optimised build (vita-perf,
# 2026-12-05). The VitaSDK toolchain sets no build type, so
# a plain configure compiled everything at -O0 with no
# optimisation at all: VPK tests 1-6 ran the per-pixel
# renderer and the YM2612/Z80 emulation unoptimised, which
# is most of why the frame rate was junk and the sound
# could not keep up.
if(DEFINED VITASDK AND NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()
if(DEFINED VITASDK)
  # Cortex-A9 tuning; NEON and the hard-float ABI are the
  # toolchain defaults, spelled out here for clarity.
  add_compile_options(-mcpu=cortex-a9 -mtune=cortex-a9 -mfpu=neon
                      -mfloat-abi=hard)
  message(STATUS "OpenStallone Vita build type: ${CMAKE_BUILD_TYPE}")
endif()

# OpenStallone is a Daybreak game project (same shape as
# Project Pearl): it builds against a daybreak-sdl checkout,
# which it expects beside this repo or via DAYBREAK_DIR.
# Blast16 comes from there: this build adds Daybreak's
# src/render/blast16 directory and links its daybreak_blast16
# target, without configuring the whole engine. Needs Daybreak
# main at 972b2a92 or later (Blast16 in its own directory).
set(DAYBREAK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../daybreak-sdl"
    CACHE PATH "Path to the daybreak-sdl checkout")
if(NOT EXISTS "${DAYBREAK_DIR}/src/render/blast16/CMakeLists.txt")
  message(FATAL_ERROR
    "daybreak-sdl main (972b2a92 or later) not found at "
    "${DAYBREAK_DIR} - clone johnkeel105/daybreak-sdl beside "
    "this repo or pass -DDAYBREAK_DIR=<path>.")
endif()

add_subdirectory(${DAYBREAK_DIR}/src/render/blast16
  ${CMAKE_CURRENT_BINARY_DIR}/daybreak_blast16)

add_subdirectory(game)
add_subdirectory(audio)
add_subdirectory(tools/romtest)
add_subdirectory(tools/enemytest)
add_subdirectory(tools/audiotest)
add_subdirectory(tools/spawncheck)

# The playable application (needs SDL3; skip with
# -DOPENSTALLONE_APP=OFF for the tools-only build).
option(OPENSTALLONE_APP "Build the OpenStallone application" ON)
if(OPENSTALLONE_APP)
  add_subdirectory(app)
  add_subdirectory(tools/editor)
endif()
