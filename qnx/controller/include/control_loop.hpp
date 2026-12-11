#pragma once

#include <atomic>
#include <cstdint>

#include "command_mailbox.hpp"
#include "cycle_sample.hpp"
#include "mode_state_machine.hpp"
#include "motor_transmitter.hpp"

namespace edgepilot {

struct ControlConfig {
    std::int64_t period_ns = 10'000'000;  // 100 Hz
    ModeConfig modes;                     // watchdog thresholds (see mode_state_machine.hpp)
    int fifo_priority = 50;               // 0 = OS default (baseline)
};

// The periodic real-time control loop. Each cycle does a small, bounded job:
//   wait for the next ABSOLUTE deadline -> read the latest command and robot
//   state (wait-free) -> update the mode state machine -> compute wheel speeds
//   -> publish outputs (wait-free) -> record a timing sample (never blocks).
// Inside the loop: no locks, no heap allocation, no printing, no I/O.
class ControlLoop {
public:
    ControlLoop(const ControlConfig& config, CommandMailbox& commands, StateMailbox& states,
                OutputBuffer& outputs, SampleRing& samples, const std::atomic<bool>& stop);
    void run();

private:
    const ControlConfig config_;
    CommandMailbox& commands_;
    StateMailbox& states_;
    OutputBuffer& outputs_;
    SampleRing& samples_;
    const std::atomic<bool>& stop_;
};

// Differential-drive inverse kinematics, scaled by `speed_scale` (0 = stopped).
MotorCommand compute_motor_command(const AICommand& cmd, std::uint32_t sequence, ControllerMode mode,
                                   double speed_scale);

}  // namespace edgepilot
