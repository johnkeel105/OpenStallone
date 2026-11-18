add_library(openstallone_game STATIC
  rom_image.cpp
  swd.cpp
  level_loader.cpp
  enemies.cpp
  frame.cpp
  frmdat.cpp
  main.cpp
  fluff.cpp
)
target_include_directories(openstallone_game PUBLIC ${CMAKE_SOURCE_DIR})
target_link_libraries(openstallone_game PUBLIC daybreak_blast16)
target_compile_features(openstallone_game PUBLIC cxx_std_20)
