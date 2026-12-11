#pragma once

#include <cstdint>

#include "edgepilot/messages.hpp"

namespace edgepilot {

enum class TransitionReason : std::uint8_t {
    None = 0,
    FirstCommand,         // STARTUP  -> NORMAL
    CommandAging,         // NORMAL   -> DEGRADED
    CommandFresh,         // DEGRADED -> NORMAL
    CommandStale,         // NORMAL/DEGRADED -> FALLBACK
    CommandsResumed,      // FALLBACK -> RECOVERY
    RecoveryComplete,     // RECOVERY -> NORMAL
    RecoveryInterrupted,  // RECOVERY -> FALLBACK
    TimingOverrun,        // any      -> FAULT
    TimingRecovered,      // FAULT    -> FALLBACK
};

struct ModeConfig {
    std::int64_t degraded_after_ns = 150'000'000;  // NORMAL -> DEGRADED above this command age
    std::int64_t healthy_gap_ns = 100'000'000;     // a "healthy" stream never goes longer than this
    std::int64_t stale_after_ns = 250'000'000;     // -> FALLBACK above this
    int confirm_commands = 3;                      // healthy streak to step UP from DEGRADED or FALLBACK
    int recovery_commands = 5;                     // further healthy streak to leave RECOVERY
    double reduced_speed_scale = 0.5;              // speed limit in DEGRADED and RECOVERY
    int fault_clear_cycles = 100;                  // clean cycles to leave FAULT (1 s at 100 Hz)
};

struct ModeDecision {
    ControllerMode mode;
    double speed_scale;           // 1.0, reduced, or 0.0 (stopped)
    TransitionReason transition;  // None unless the mode changed this cycle
};

// The controller's operating-mode state machine.
// Rule: step DOWN (slower / stop) immediately; step UP (faster) only on
// evidence, i.e. a streak of commands with no gap longer than healthy_gap_ns.
// A single fresh command is never enough to speed up again, which prevents
// oscillation when the AI is overloaded.
// Pure logic: no clocks, no I/O, no allocation.
class ModeStateMachine {
public:
    explicit ModeStateMachine(const ModeConfig& config) : config_(config) {}

    // Call once per control cycle.
    //   command_age_ns: age of the newest valid command, or -1 if none ever arrived
    //   new_command:    a command arrived since the previous cycle
    //   timing_overrun: the previous control cycle missed its deadline
    ModeDecision update(std::int64_t command_age_ns, bool new_command, bool timing_overrun);

    ControllerMode mode() const { return mode_; }
    int healthy_streak() const { return streak_; }

private:
    ModeDecision change(ControllerMode to, TransitionReason why);
    ModeDecision stay() const;
    double scale_for(ControllerMode mode) const;

    ModeConfig config_;
    ControllerMode mode_ = ControllerMode::Startup;
    int streak_ = 0;  // consecutive commands with no gap > healthy_gap_ns
    int clean_cycles_needed_ = 0;
};

const char* mode_name(ControllerMode mode);
const char* reason_name(TransitionReason reason);

}  // namespace edgepilot
