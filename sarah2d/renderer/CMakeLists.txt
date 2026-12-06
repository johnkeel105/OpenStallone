# Sarah 2D Engine — tile renderer.
# A Genesis/Mega Drive style VDP model (tile planes, window,
# linked sprites, CRAM palettes) rasterised on the CPU into
# an RGBA8 framebuffer. Pure CPU: no renderer, shader or
# asset dependency, and no SDL, so it builds and tests on
# its own. This copy is the source.
add_library(sarah2d_renderer STATIC
  sarah2d_renderer.cpp)
# Consumers include "renderer/sarah2d_renderer.h".
target_include_directories(sarah2d_renderer PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_compile_features(sarah2d_renderer PUBLIC cxx_std_20)
