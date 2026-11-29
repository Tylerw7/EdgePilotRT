cmake_minimum_required(VERSION 3.16)
project(EdgePilotRT VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Code shared by both sides (message formats, protocol version).
add_subdirectory(shared/protocol)

if(CMAKE_SYSTEM_NAME STREQUAL "QNX")
  message(STATUS "EdgePilot RT: building QNX target components")
  add_subdirectory(qnx/controller)
else()
  message(STATUS "EdgePilot RT: building host components")
  enable_testing()
  add_subdirectory(host/ai_worker)
  add_subdirectory(tests/unit)
endif()
