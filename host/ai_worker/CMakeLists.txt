# Reusable AI logic (also used by the unit tests).
add_library(edgepilot_ai_core STATIC src/workload.cpp src/policy.cpp)
target_include_directories(edgepilot_ai_core PUBLIC include)
target_link_libraries(edgepilot_ai_core PUBLIC edgepilot_protocol)
target_compile_options(edgepilot_ai_core PRIVATE -Wall -Wextra)

add_executable(edgepilot_ai_worker src/main.cpp)
target_link_libraries(edgepilot_ai_worker PRIVATE edgepilot_ai_core edgepilot_net)
target_compile_options(edgepilot_ai_worker PRIVATE -Wall -Wextra)
