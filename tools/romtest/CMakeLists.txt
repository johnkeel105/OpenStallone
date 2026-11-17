add_executable(romtest main.cpp)
target_link_libraries(romtest PRIVATE openstallone_game)
target_compile_features(romtest PRIVATE cxx_std_20)
