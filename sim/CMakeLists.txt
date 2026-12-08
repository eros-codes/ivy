# Qt desktop simulator for the desk robot.
set(CMAKE_AUTOMOC ON)

if(Qt6_FOUND)
  set(SIM_QT_LIBS Qt6::Widgets)
  find_package(Qt6 QUIET COMPONENTS Multimedia)
  if(Qt6Multimedia_FOUND)
    list(APPEND SIM_QT_LIBS Qt6::Multimedia)
    set(SIM_AUDIO ON)
  endif()
else()
  set(SIM_QT_LIBS Qt5::Widgets)
endif()

add_executable(robot_sim
  main.cpp
  SimWindow.h SimWindow.cpp
  SimDevices.h SimDevices.cpp
  SimViews.h SimViews.cpp
)
target_link_libraries(robot_sim PRIVATE robot_core ${SIM_QT_LIBS})
target_include_directories(robot_sim PRIVATE ${CMAKE_SOURCE_DIR}/support)
if(SIM_AUDIO)
  target_compile_definitions(robot_sim PRIVATE SIM_HAS_AUDIO=1)
  message(STATUS "robot_sim: sound output enabled (Qt Multimedia)")
else()
  message(STATUS "robot_sim: Qt Multimedia not found → sounds are only logged")
endif()
