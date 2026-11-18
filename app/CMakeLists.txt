# OpenStallone — the playable application.
#
# Links the converted game (openstallone_game) against
# Blast16 and SDL3, and provides every engine-service hook
# the game calls. SDL3 comes from a system/package install
# when available, else it is vendored from source (the same
# policy as Project Pearl).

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

add_executable(openstallone_app main.cpp)
set_target_properties(openstallone_app PROPERTIES
  OUTPUT_NAME OpenStallone
  WIN32_EXECUTABLE OFF)
target_link_libraries(openstallone_app PRIVATE
  openstallone_game openstallone_audio daybreak_blast16 SDL3::SDL3)

# Ship a self-contained exe: with llvm-mingw the C++ runtime
# otherwise arrives as libc++.dll / libunwind.dll, which end
# users don't have (v0.1.0 shipped without them — the exe
# refused to start). Link the runtime statically.
if(WIN32 AND CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  target_link_options(openstallone_app PRIVATE
    -static)
endif()

# Beside the executable on Windows, SDL3.dll must ship.
if(WIN32 AND TARGET SDL3::SDL3-shared)
  add_custom_command(TARGET openstallone_app POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
      $<TARGET_FILE:SDL3::SDL3-shared>
      $<TARGET_FILE_DIR:openstallone_app>)
endif()
