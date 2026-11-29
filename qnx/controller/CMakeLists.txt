add_executable(edgepilot_controller src/main.cpp)
target_link_libraries(edgepilot_controller PRIVATE edgepilot_comm)
target_compile_options(edgepilot_controller PRIVATE -Wall -Wextra)
