# Shared by the QNX controller and the host programs.
add_library(edgepilot_protocol STATIC src/wire.cpp)
target_include_directories(edgepilot_protocol PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_options(edgepilot_protocol PRIVATE -Wall -Wextra)
