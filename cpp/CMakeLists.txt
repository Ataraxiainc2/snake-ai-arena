cmake_minimum_required(VERSION 3.22)
project(SnakeBattleRoyale CXX)

# The engine is portable C++20 (no platform code); the loader and the runner are the PC/phone shells around it.
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
option(SBR_RUNNER "Build the command-line runner" ON)
option(SBR_GAME "Build the game module of the Snake ROM (ISSAGAMDROID) and its harness" ON)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

# The game module is a shared library holding the engine: everything position-independent.
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# Same float results everywhere: no fused multiply-add, no fast-math.
add_compile_options(-ffp-contract=off -fno-fast-math)
if(WIN32)
  add_compile_definitions(_ALLOW_COMPILER_AND_STL_VERSION_MISMATCH _CRT_SECURE_NO_WARNINGS)
endif()

add_library(sbr_engine STATIC
  engine/arena.cpp
  engine/brain.cpp
  engine/snake_features.cpp
  engine/food_race.cpp
  engine/palette.cpp
  engine/point_grid.cpp
  engine/standings.cpp
  engine/telemetry.cpp
)
target_include_directories(sbr_engine PUBLIC include engine)
find_package(Threads REQUIRED)
target_link_libraries(sbr_engine PUBLIC Threads::Threads)

add_library(sbr_loader STATIC loader/bundle_loader.cpp)
target_include_directories(sbr_loader PUBLIC loader)
target_link_libraries(sbr_loader PUBLIC sbr_engine ${CMAKE_DL_LIBS})

if(SBR_RUNNER)
  add_executable(sbr runner/main.cpp runner/common.cpp runner/bench.cpp runner/run.cpp runner/check.cpp)
  target_link_libraries(sbr PRIVATE sbr_engine sbr_loader)
  if(ANDROID)
    target_link_options(sbr PRIVATE -static-libstdc++)
  endif()
endif()

if(SBR_GAME)
  set(SBR_GAME_SOURCES game/budget.cpp game/canvas.cpp game/commentary.cpp game/json.cpp game/looks.cpp game/match.cpp
      game/records.cpp game/sha256.cpp game/snake_game.cpp game/text.cpp game/updates.cpp game/watch.cpp)
  set_source_files_properties(${SBR_GAME_SOURCES} PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra;-Wshadow")
  if(ANDROID)
    # game.so: what ISSAGAMDROID loads from the ROM; it exports only gamdroid_game
    add_library(snake_game SHARED ${SBR_GAME_SOURCES})
    target_include_directories(snake_game PRIVATE game)
    target_link_libraries(snake_game PRIVATE sbr_engine sbr_loader)
    set_target_properties(snake_game PROPERTIES OUTPUT_NAME game PREFIX "" CXX_VISIBILITY_PRESET hidden)
    target_link_options(snake_game PRIVATE -static-libstdc++ -Wl,--exclude-libs,ALL -Wl,--gc-sections
                        -Wl,-z,max-page-size=16384)
  endif()
  # the same game in a program that plays scripted frames and writes them as pictures (PC; on the phone over adb)
  add_executable(game_harness tests/game_harness.cpp ${SBR_GAME_SOURCES})
  target_include_directories(game_harness PRIVATE game)
  target_link_libraries(game_harness PRIVATE sbr_engine sbr_loader)
  if(NOT ANDROID)
    # every snake's look its own on a crowded board
    add_executable(looks_test tests/looks_test.cpp game/looks.cpp)
    target_include_directories(looks_test PRIVATE game)
    target_link_libraries(looks_test PRIVATE sbr_engine)
    # every line the voice can read, in the three languages, written for the ear; and the AI's prompt
    add_executable(voice_test tests/voice_test.cpp ${SBR_GAME_SOURCES})
    target_include_directories(voice_test PRIVATE game)
    target_link_libraries(voice_test PRIVATE sbr_engine sbr_loader)
  endif()
  if(ANDROID)
    target_link_libraries(game_harness PRIVATE android)
    target_link_options(game_harness PRIVATE -static-libstdc++)
  endif()
endif()
