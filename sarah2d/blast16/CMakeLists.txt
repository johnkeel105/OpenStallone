# Sarah 2D Engine — Blast16 tile renderer.
# A Genesis/Mega Drive style VDP model (tile planes, window,
# linked sprites, CRAM palettes) rasterised on the CPU into
# an RGBA8 framebuffer. Pure CPU: no renderer, shader or
# asset dependency, and no SDL, so it builds and tests on
# its own. This copy is the source; Daybreak imports it as
# its Blast16.
add_library(sarah2d_blast16 STATIC
  blast16_renderer.cpp)
# Consumers include "blast16/blast16_renderer.h".
target_include_directories(sarah2d_blast16 PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_compile_features(sarah2d_blast16 PUBLIC cxx_std_20)
