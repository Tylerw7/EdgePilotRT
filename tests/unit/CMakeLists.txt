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

add_executable(test_sequence_filter test_sequence_filter.cpp)
target_link_libraries(test_sequence_filter PRIVATE edgepilot_protocol)
add_test(NAME sequence_filter COMMAND test_sequence_filter)

add_executable(test_triple_buffer test_triple_buffer.cpp)
target_link_libraries(test_triple_buffer PRIVATE edgepilot_rt)
add_test(NAME triple_buffer COMMAND test_triple_buffer)

add_executable(test_spsc_ring test_spsc_ring.cpp)
target_link_libraries(test_spsc_ring PRIVATE edgepilot_rt)
add_test(NAME spsc_ring COMMAND test_spsc_ring)

# Controller logic tests only exist in the QNX build.
if(TARGET edgepilot_control)
  add_executable(test_motor_math test_motor_math.cpp)
  target_link_libraries(test_motor_math PRIVATE edgepilot_control)
  add_test(NAME motor_math COMMAND test_motor_math)
endif()

add_executable(test_mode_state_machine test_mode_state_machine.cpp)
target_link_libraries(test_mode_state_machine PRIVATE edgepilot_watchdog)
add_test(NAME mode_state_machine COMMAND test_mode_state_machine)
