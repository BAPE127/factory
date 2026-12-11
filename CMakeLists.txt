cmake_minimum_required(VERSION 3.16)
project(FactoryFrontier CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
add_compile_options(-Wall -Wextra)

# Simulation core: pure C++, no SDL, deterministic, headless-testable.
file(GLOB SIM_SRC CONFIGURE_DEPENDS src/sim/*.cpp)
add_library(ffsim STATIC ${SIM_SRC})
target_include_directories(ffsim PUBLIC src)

# Procedural audio synthesiser: pure C++, no SDL.
file(GLOB AUDIO_SRC CONFIGURE_DEPENDS src/audio/*.cpp)
add_library(ffaudio STATIC ${AUDIO_SRC})
target_include_directories(ffaudio PUBLIC src)

# Headless tests (build everywhere, including cross builds without SDL).
add_executable(ff_tests tests/test_main.cpp)
target_link_libraries(ff_tests ffsim ffaudio)
add_executable(ff_bench tests/bench.cpp)
target_link_libraries(ff_bench ffsim)
add_executable(ff_soak tests/fuzz.cpp)
target_link_libraries(ff_soak ffsim)
enable_testing()
add_test(NAME sim COMMAND ff_tests)

# Game executable (SDL2). Optional so the sim can be built/tested without SDL.
find_package(SDL2 QUIET)
if(SDL2_FOUND)
  file(GLOB GAME_SRC CONFIGURE_DEPENDS src/game/*.cpp)
  add_executable(factoryfrontier ${GAME_SRC})
  target_link_libraries(factoryfrontier ffsim ffaudio SDL2::SDL2)
else()
  message(WARNING "SDL2 not found: building simulation + tests only")
endif()
