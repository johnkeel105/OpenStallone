add_library(openstallone_audio STATIC
  z80.cpp
  ym2612.cpp
  psg.cpp
  gems_player.cpp)
target_include_directories(openstallone_audio PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_compile_features(openstallone_audio PUBLIC cxx_std_20)
