cmake_minimum_required(VERSION 3.20)
project(CabinetLauncher CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

find_package(SDL3 REQUIRED CONFIG)
find_package(PkgConfig REQUIRED)
pkg_check_modules(GLES REQUIRED IMPORTED_TARGET glesv2)

# Logic with no display dependency, shared with the tests
add_library(core STATIC src/playlist.cpp src/panel.cpp src/config.cpp
                        src/activity.cpp src/leds.cpp)
target_include_directories(core PUBLIC src)
target_compile_options(core PRIVATE -Wall -Wextra)

add_executable(CabinetLauncher src/main.cpp src/ambient.cpp src/renderer.cpp src/target.cpp src/sway.cpp)
target_include_directories(CabinetLauncher SYSTEM PRIVATE third_party)
target_compile_options(CabinetLauncher PRIVATE -Wall -Wextra)
target_link_libraries(CabinetLauncher PRIVATE core SDL3::SDL3 PkgConfig::GLES)

enable_testing()
add_executable(tests tests/tests.cpp)
target_compile_options(tests PRIVATE -Wall -Wextra)
target_link_libraries(tests PRIVATE core)
add_test(NAME core COMMAND tests)
