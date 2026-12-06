#pragma once

// Thin, explicit wrappers around the POSIX real-time APIs used on QNX.
// Every function reports failure; nothing fails silently.

#include <cstdint>

namespace edgepilot::rt {

// Current CLOCK_MONOTONIC time in nanoseconds (never jumps backwards).
std::int64_t now_ns();

// Sleep until an ABSOLUTE CLOCK_MONOTONIC time (clock_nanosleep + TIMER_ABSTIME).
void sleep_until_ns(std::int64_t deadline_ns);

// Switch the calling thread to SCHED_FIFO at `priority`.
// Returns 0 on success, otherwise an errno value (e.g. EPERM, EINVAL).
int set_current_thread_fifo(int priority);

struct SchedInfo {
    int policy;
    int priority;
};
SchedInfo current_thread_sched();  // what the OS actually applied
const char* policy_name(int policy);

// Applies SCHED_FIFO `fifo_priority` to the calling thread (0 = keep the OS
// default) and prints what was ACTUALLY applied. Returns false on failure.
bool configure_current_thread(const char* name, int fifo_priority);

// Lock all current and future memory into RAM so the loop never waits on a
// page fault. Returns 0 on success, otherwise an errno value.
int lock_all_memory();

}  // namespace edgepilot::rt
