add_executable(enemytest main.cpp)
target_link_libraries(enemytest PRIVATE openstallone_game)
target_compile_features(enemytest PRIVATE cxx_std_20)
