#pragma once

#include <atomic>
#include <cstdint>

#include "command_mailbox.hpp"
#include "cycle_sample.hpp"
#include "motor_transmitter.hpp"

namespace edgepilot {

struct ControlConfig {
    std::int64_t period_ns = 10'000'000;            // 100 Hz
    std::int64_t command_timeout_ns = 250'000'000;  // older command -> FALLBACK
    int fifo_priority = 50;                         // 0 = OS default (baseline)
};

// The periodic real-time control loop. Each cycle does a small, bounded job:
//   wait for the next ABSOLUTE deadline -> read the latest command (wait-free)
//   -> choose the mode -> compute wheel speeds -> publish outputs (wait-free)
//   -> record a timing sample (never blocks).
// Inside the loop: no locks, no heap allocation, no printing, no I/O.
class ControlLoop {
public:
    ControlLoop(const ControlConfig& config, CommandMailbox& mailbox, OutputBuffer& outputs,
                SampleRing& samples, const std::atomic<bool>& stop);
    void run();  // runs on the calling thread until `stop` becomes true

private:
    const ControlConfig config_;
    CommandMailbox& mailbox_;
    OutputBuffer& outputs_;
    SampleRing& samples_;
    const std::atomic<bool>& stop_;
};

// Differential-drive inverse kinematics; wheels are 0 in any mode but NORMAL.
MotorCommand compute_motor_command(const AICommand& cmd, std::uint32_t sequence, ControllerMode mode);

}  // namespace edgepilot
