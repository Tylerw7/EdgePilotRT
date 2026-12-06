find_package(Threads REQUIRED)

add_executable(rt_probe rt_probe.cpp)
target_link_libraries(rt_probe PRIVATE edgepilot_sched)
target_compile_options(rt_probe PRIVATE -Wall -Wextra)

add_executable(cpu_hog cpu_hog.cpp)
target_link_libraries(cpu_hog PRIVATE Threads::Threads)
target_compile_options(cpu_hog PRIVATE -Wall -Wextra)
