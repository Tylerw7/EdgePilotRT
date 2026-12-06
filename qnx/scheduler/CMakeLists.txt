add_library(edgepilot_sched STATIC src/rt_scheduling.cpp)
target_include_directories(edgepilot_sched PUBLIC include)
target_compile_options(edgepilot_sched PRIVATE -Wall -Wextra)
