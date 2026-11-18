cmake_minimum_required(VERSION 3.20)
project(OpenStallone LANGUAGES CXX)

# OpenStallone is a Daybreak game project (same shape as
# Project Pearl): it builds against a daybreak-sdl checkout,
# which it expects beside this repo or via DAYBREAK_DIR.
# Blast16 (daybreak_blast16) comes from there.
set(DAYBREAK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../daybreak-sdl"
    CACHE PATH "Path to the daybreak-sdl checkout")
if(NOT EXISTS "${DAYBREAK_DIR}/src/render/blast16/blast16_renderer.cpp")
  message(FATAL_ERROR
    "daybreak-sdl not found at ${DAYBREAK_DIR} - clone "
    "johnkeel105/daybreak-sdl beside this repo (branch "
    "blast16-renderer until the Blast16 PR merges) or pass "
    "-DDAYBREAK_DIR=<path>.")
endif()

add_library(daybreak_blast16 STATIC
  ${DAYBREAK_DIR}/src/render/blast16/blast16_renderer.cpp)
target_include_directories(daybreak_blast16 PUBLIC ${DAYBREAK_DIR})
target_compile_features(daybreak_blast16 PUBLIC cxx_std_20)

add_subdirectory(game)
add_subdirectory(audio)
add_subdirectory(tools/romtest)
add_subdirectory(tools/enemytest)
add_subdirectory(tools/audiotest)

# The playable application (needs SDL3; skip with
# -DOPENSTALLONE_APP=OFF for the tools-only build).
option(OPENSTALLONE_APP "Build the OpenStallone application" ON)
if(OPENSTALLONE_APP)
  add_subdirectory(app)
endif()
