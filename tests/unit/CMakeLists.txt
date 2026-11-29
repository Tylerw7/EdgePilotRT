# Wire-format tests build for both host and QNX.
add_executable(test_wire test_wire.cpp)
target_link_libraries(test_wire PRIVATE edgepilot_protocol)
add_test(NAME wire COMMAND test_wire)

# AI worker tests only exist in the host build.
if(TARGET edgepilot_ai_core)
  add_executable(test_ai_worker test_ai_worker.cpp)
  target_link_libraries(test_ai_worker PRIVATE edgepilot_ai_core)
  add_test(NAME ai_worker COMMAND test_ai_worker)
endif()
