add_library(edgepilot_net STATIC src/udp_socket.cpp)
target_include_directories(edgepilot_net PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_options(edgepilot_net PRIVATE -Wall -Wextra)
if(CMAKE_SYSTEM_NAME STREQUAL "QNX")
  # On QNX, socket functions live in libsocket.
  target_link_libraries(edgepilot_net PUBLIC socket)
endif()
