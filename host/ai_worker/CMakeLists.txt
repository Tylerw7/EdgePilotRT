add_executable(edgepilot_ai_worker src/main.cpp)
target_link_libraries(edgepilot_ai_worker PRIVATE edgepilot_protocol)
target_compile_options(edgepilot_ai_worker PRIVATE -Wall -Wextra)
