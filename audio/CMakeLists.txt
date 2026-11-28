add_library(openstallone_audio STATIC
  z80.cpp
  ym2612.cpp
  ymfm_ym2612.cpp
  ymfm/ymfm_adpcm.cpp
  ymfm/ymfm_opn.cpp
  ymfm/ymfm_ssg.cpp
  psg.cpp
  gems_player.cpp)
target_include_directories(openstallone_audio PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_compile_features(openstallone_audio PUBLIC cxx_std_20)
