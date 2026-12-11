cmake_minimum_required(VERSION 3.16)
project(EdgePilotRT VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

enable_testing()

# Shared by both sides.
add_subdirectory(shared/protocol)
add_subdirectory(shared/net)
add_subdirectory(shared/rt)
add_subdirectory(qnx/watchdog)   # pure logic: also built and tested on the host

if(CMAKE_SYSTEM_NAME STREQUAL "QNX")
  message(STATUS "EdgePilot RT: building QNX target components")
  add_subdirectory(qnx/scheduler)
  add_subdirectory(qnx/communication)
  add_subdirectory(qnx/telemetry)
  add_subdirectory(qnx/controller)
  add_subdirectory(qnx/tools)
else()
  message(STATUS "EdgePilot RT: building host components")
  add_subdirectory(host/ai_worker)
  add_subdirectory(host/webots_bridge)
endif()

add_subdirectory(tests/unit)
