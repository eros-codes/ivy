# =============================================================================
# Desk Robot — desktop build (core library + tests + tools + Qt simulator)
# The ESP32 firmware is built separately with PlatformIO (see firmware/).
# =============================================================================
cmake_minimum_required(VERSION 3.16)
project(desk_robot LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
if(MSVC)
  add_compile_options(/utf-8)   # sources contain Persian comments (UTF-8)
endif()

option(ROBOT_BUILD_SIM "Build the Qt desktop simulator" ON)
option(ROBOT_BUILD_TESTS "Build unit tests" ON)
option(ROBOT_BUILD_TOOLS "Build command-line tools" ON)

# ----------------------------------------------------------------- core ------
file(GLOB_RECURSE ROBOT_CORE_SOURCES CONFIGURE_DEPENDS lib/robot_core/src/*.cpp)
add_library(robot_core STATIC ${ROBOT_CORE_SOURCES})
target_include_directories(robot_core PUBLIC lib/robot_core/src)
if(MSVC)
  target_compile_options(robot_core PRIVATE /W4)
else()
  target_compile_options(robot_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

# ---------------------------------------------------------------- tests ------
if(ROBOT_BUILD_TESTS)
  file(GLOB ROBOT_TEST_SOURCES CONFIGURE_DEPENDS tests/*.cpp)
  add_executable(robot_tests ${ROBOT_TEST_SOURCES})
  target_link_libraries(robot_tests PRIVATE robot_core)
  target_include_directories(robot_tests PRIVATE tests support)
  enable_testing()
  add_test(NAME robot_tests COMMAND robot_tests)
endif()

# ---------------------------------------------------------------- tools ------
if(ROBOT_BUILD_TOOLS)
  foreach(tool sound_export imu_replay music_replay music_eval vision_eval face_gallery)
    if(EXISTS ${CMAKE_SOURCE_DIR}/tools/cpp/${tool}.cpp)
      add_executable(${tool} tools/cpp/${tool}.cpp)
      target_link_libraries(${tool} PRIVATE robot_core)
      target_include_directories(${tool} PRIVATE tools/cpp support)
    endif()
  endforeach()
endif()

# ------------------------------------------------------------ simulator ------
if(ROBOT_BUILD_SIM)
  find_package(Qt6 QUIET COMPONENTS Widgets)
  if(NOT Qt6_FOUND)
    find_package(Qt5 QUIET COMPONENTS Widgets)
  endif()
  if(Qt6_FOUND OR Qt5_FOUND)
    add_subdirectory(sim)
  else()
    message(WARNING "Qt not found → simulator skipped. Install Qt 6 (Widgets) or set CMAKE_PREFIX_PATH.")
  endif()
endif()
