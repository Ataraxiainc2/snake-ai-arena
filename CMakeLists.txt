cmake_minimum_required(VERSION 3.22)
project(SnakeBattleRoyale CXX)

# The engine is portable C++20 (no platform code); the loader and the runner are the PC/phone shells around it.
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
option(SBR_RUNNER "Build the command-line runner" ON)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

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
