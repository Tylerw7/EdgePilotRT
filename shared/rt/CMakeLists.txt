# Header-only lock-free primitives shared by QNX and host code.
find_package(Threads REQUIRED)
add_library(edgepilot_rt INTERFACE)
target_include_directories(edgepilot_rt INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(edgepilot_rt INTERFACE Threads::Threads)
