# OpenStallone level editor: select-and-paint editing of a
# level's blocks, tiles and maps, saved as .oslevel packs the
# game loads as overrides.
if(NOT TARGET SDL3::SDL3)
  find_package(SDL3 CONFIG QUIET)
endif()
if(NOT TARGET SDL3::SDL3)
  include(FetchContent)
  set(SDL_SHARED OFF CACHE BOOL "" FORCE)
  set(SDL_STATIC ON CACHE BOOL "" FORCE)
  set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
  FetchContent_Declare(SDL3
    GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
    GIT_TAG release-3.2.10
    GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(SDL3)
endif()

add_executable(openstallone_editor main.cpp)
set_target_properties(openstallone_editor PROPERTIES
  OUTPUT_NAME OpenStalloneEditor
  WIN32_EXECUTABLE OFF)
target_link_libraries(openstallone_editor PRIVATE
  openstallone_game SDL3::SDL3)
target_compile_features(openstallone_editor PRIVATE cxx_std_20)
if(WIN32 AND CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  target_link_options(openstallone_editor PRIVATE -static)
endif()
