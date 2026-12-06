# OpenStallone — the playable application.
#
# Links the converted game (openstallone_game) against
# Sarah 2D and SDL3, and provides every engine-service hook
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
if(WIN32)
  # App icon: Gabe's panel portrait (Tyler, 2026-12-04).
  target_sources(openstallone_app PRIVATE openstallone.rc)
endif()
set_target_properties(openstallone_app PROPERTIES
  OUTPUT_NAME OpenStallone
  WIN32_EXECUTABLE OFF)
target_link_libraries(openstallone_app PRIVATE
  openstallone_game openstallone_audio sarah2d_renderer SDL3::SDL3)
if(DEFINED VITASDK)
  include("${VITASDK}/share/vita.cmake")
  # SDL3's native VITA gxm renderer presents (no vitaGL,
  # no runtime shader compiler); vita_present.cpp holds the
  # renderer selection, clocks, pad and logs.
  target_sources(openstallone_app PRIVATE vita_present.cpp)
  target_link_libraries(openstallone_app PRIVATE
    SceGxm_stub SceDisplay_stub SceCtrl_stub ScePower_stub
    SceAppMgr_stub SceSysmodule_stub SceCommonDialog_stub)

  vita_create_self(openstallone_self OpenStallone)
  # The velf step depends on the app binary by file only;
  # make the target order explicit so one
  # `--target openstallone_vpk-vpk` builds everything.
  if(TARGET OpenStallone-velf)
    add_dependencies(OpenStallone-velf openstallone_app)
  endif()
  # LiveArea: Gabe icon0, plus pic0 / bg / startup / template
  # built from app/sce_sys/art/keyart.jpg (Tyler's key art).
  vita_create_vpk(openstallone_vpk OSST00001 openstallone_self
    VERSION "01.25"
    NAME "OpenStallone"
    FILE ${CMAKE_CURRENT_SOURCE_DIR}/sce_sys/icon0.png sce_sys/icon0.png
    FILE ${CMAKE_CURRENT_SOURCE_DIR}/sce_sys/pic0.png sce_sys/pic0.png
    FILE ${CMAKE_CURRENT_SOURCE_DIR}/sce_sys/livearea/contents/bg.png sce_sys/livearea/contents/bg.png
    FILE ${CMAKE_CURRENT_SOURCE_DIR}/sce_sys/livearea/contents/startup.png sce_sys/livearea/contents/startup.png
    FILE ${CMAKE_CURRENT_SOURCE_DIR}/sce_sys/livearea/contents/template.xml sce_sys/livearea/contents/template.xml)
endif()

# Optional OpenAL Soft playback backend (the --audio-backend
# option in main.cpp; the default backend at runtime when
# built in). Same policy as SDL3 above: a system/package
# install when available, else vendored from source. Turn
# off with -DOPENSTALLONE_OPENAL=OFF — the shell then builds
# SDL-only and --audio-backend=openal falls back with a
# warning. Skipped under the Vita toolchain.
option(OPENSTALLONE_OPENAL "Build the OpenAL audio backend option" ON)
if(OPENSTALLONE_OPENAL AND NOT CMAKE_SYSTEM_NAME STREQUAL "Vita")
  find_package(OpenAL CONFIG QUIET)
  if(NOT TARGET OpenAL::OpenAL AND NOT OPENAL_LIBRARY)
    find_package(OpenAL MODULE QUIET)
  endif()
  if(NOT TARGET OpenAL::OpenAL AND NOT OPENAL_LIBRARY)
    include(FetchContent)
    set(ALSOFT_UTILS OFF CACHE BOOL "" FORCE)
    set(ALSOFT_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(ALSOFT_TESTS OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(OpenALSoft
      GIT_REPOSITORY https://github.com/kcat/openal-soft.git
      GIT_TAG 1.24.3
      GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(OpenALSoft)
  endif()
  if(TARGET OpenAL::OpenAL)
    target_link_libraries(openstallone_app PRIVATE OpenAL::OpenAL)
    target_compile_definitions(openstallone_app PRIVATE
      OPENSTALLONE_HAVE_OPENAL=1)
    message(STATUS "OpenStallone: OpenAL backend enabled")
  elseif(OPENAL_LIBRARY)
    target_include_directories(openstallone_app PRIVATE
      ${OPENAL_INCLUDE_DIR})
    target_link_libraries(openstallone_app PRIVATE ${OPENAL_LIBRARY})
    target_compile_definitions(openstallone_app PRIVATE
      OPENSTALLONE_HAVE_OPENAL=1)
    message(STATUS "OpenStallone: OpenAL backend enabled")
  else()
    message(STATUS
      "OpenStallone: OpenAL not found; SDL backend only")
  endif()
  # Ship a vendored shared OpenAL Soft beside the exe on
  # Windows (same reason as the SDL3.dll copy below).
  if(WIN32 AND TARGET OpenAL)
    get_target_property(_openal_type OpenAL TYPE)
    if(_openal_type STREQUAL "SHARED_LIBRARY")
      add_custom_command(TARGET openstallone_app POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
          $<TARGET_FILE:OpenAL>
          $<TARGET_FILE_DIR:openstallone_app>)
    endif()
  endif()
endif()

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
