cmake_minimum_required(VERSION 3.20)
project(witch_shooter LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

set(GAME_SOURCES
  src/sim.c
  src/draw.c
  src/sprites.c
  src/synth.c
)

if(PSP)
  # PSP build, configured with psp-cmake inside the pspdev SDK (build_psp.bat).
  # raylib comes from the SDK's own PSP port.
  find_package(raylib REQUIRED)

  add_executable(witch_shooter ${GAME_SOURCES} src/main_psp.c src/audio_psp.c src/gfx_psp.c)
  target_compile_definitions(witch_shooter PRIVATE PLATFORM_PSP)
  target_compile_options(witch_shooter PRIVATE -O2 -Wall -Wextra -Wdouble-promotion -Wno-missing-field-initializers)
  target_link_libraries(witch_shooter PRIVATE raylib pspaudio psppower)

  create_pbp_file(
    TARGET witch_shooter
    TITLE "Witch Shooter"
    ICON_PATH "${CMAKE_SOURCE_DIR}/psp/ICON0.PNG"
    BUILD_PRX
  )
else()
  # Desktop build: fetch and build raylib 6.2 (the version the original Odin
  # game used) from source.
  include(FetchContent)
  set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
  set(BUILD_GAMES OFF CACHE BOOL "" FORCE)
  FetchContent_Declare(raylib
    URL https://github.com/raysan5/raylib/archive/refs/tags/6.2.tar.gz
    URL_HASH SHA256=df7a13129b1bec9e73a6962efff170beba310ee6eab8f94cd000b7316b4db5ee
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
  )
  FetchContent_MakeAvailable(raylib)

  add_executable(witch_shooter ${GAME_SOURCES} src/main_desktop.c src/audio_raylib.c src/gfx_raylib.c)
  target_link_libraries(witch_shooter PRIVATE raylib)
  if(MSVC)
    target_compile_options(witch_shooter PRIVATE /W4)
  else()
    target_compile_options(witch_shooter PRIVATE -Wall -Wextra -Wno-missing-field-initializers)
    target_link_libraries(witch_shooter PRIVATE m)
  endif()
endif()
