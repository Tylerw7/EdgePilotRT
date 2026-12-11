#pragma once

#include <cstddef>
#include <cstdint>

#include "edgepilot/messages.hpp"
#include "edgepilot/spsc_ring.hpp"
#include "mode_state_machine.hpp"

namespace edgepilot {

// One record per control cycle, produced by the control loop.
struct CycleSample {
    std::uint64_t cycle = 0;
    std::int64_t scheduled_ns = 0;      // scheduled wake time, relative to the first cycle
    std::int64_t wake_latency_ns = 0;   // actual wake - scheduled wake
    std::int64_t interval_ns = 0;       // time since the previous wake (0 on the first cycle)
    std::int64_t exec_ns = 0;           // time spent doing the cycle's work
    std::int64_t command_age_ns = -1;   // age of the newest command at wake time, -1 if none yet
    std::uint32_t skipped_periods = 0;  // periods skipped after an overrun
    ControllerMode mode = ControllerMode::Startup;
    TransitionReason transition = TransitionReason::None;  // set on the cycle the mode changed
    bool deadline_miss = false;         // finished after the NEXT cycle's scheduled start
};

constexpr std::size_t kSampleRingCapacity = 4096;  // about 40 s of samples at 100 Hz
using SampleRing = rt::SpscRing<CycleSample, kSampleRingCapacity>;

}  // namespace edgepilot
