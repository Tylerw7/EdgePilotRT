# Pure logic: built for BOTH host and QNX, so its tests run everywhere.
add_library(edgepilot_watchdog STATIC src/mode_state_machine.cpp)
target_include_directories(edgepilot_watchdog PUBLIC include)
target_link_libraries(edgepilot_watchdog PUBLIC edgepilot_protocol)
target_compile_options(edgepilot_watchdog PRIVATE -Wall -Wextra)
