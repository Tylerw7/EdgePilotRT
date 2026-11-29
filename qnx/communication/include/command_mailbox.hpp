#pragma once

#include <chrono>
#include <mutex>

#include "edgepilot/messages.hpp"

namespace edgepilot {

// steady_clock is monotonic (on QNX it maps to CLOCK_MONOTONIC): it never
// jumps when the wall-clock time changes, so durations are always valid.
using MonoClock = std::chrono::steady_clock;

struct ReceivedCommand {
    AICommand command;
    MonoClock::time_point received_at{};  // local QNX time, never the sender's clock
    bool valid = false;
};

// Latest-value mailbox shared by the receive thread (writer) and the control
// loop (reader). The lock is held only long enough to copy one small struct,
// so any wait is short and bounded. Phase 5 revisits this for real-time use.
class CommandMailbox {
public:
    void publish(const ReceivedCommand& rc) {
        std::lock_guard<std::mutex> lock(mutex_);
        latest_ = rc;
    }
    ReceivedCommand latest() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return latest_;
    }

private:
    mutable std::mutex mutex_;
    ReceivedCommand latest_;
};

}  // namespace edgepilot
