#include "mode_state_machine.hpp"

namespace edgepilot {

double ModeStateMachine::scale_for(ControllerMode mode) const {
    switch (mode) {
        case ControllerMode::Normal:   return 1.0;
        case ControllerMode::Degraded:
        case ControllerMode::Recovery: return config_.reduced_speed_scale;
        default:                       return 0.0;  // STARTUP, FALLBACK, FAULT: stopped
    }
}

ModeDecision ModeStateMachine::change(ControllerMode to, TransitionReason why) {
    mode_ = to;
    return {mode_, scale_for(mode_), why};
}

ModeDecision ModeStateMachine::stay() const { return {mode_, scale_for(mode_), TransitionReason::None}; }

ModeDecision ModeStateMachine::update(std::int64_t age, bool new_command, bool timing_overrun) {
    const bool have_command = age >= 0;
    const bool stale = !have_command || age > config_.stale_after_ns;

    // Evidence of a healthy stream: any gap longer than healthy_gap_ns breaks
    // the streak; each new command while the gap stays short extends it.
    if (!have_command || age > config_.healthy_gap_ns) {
        streak_ = 0;
    } else if (new_command) {
        ++streak_;
    }

    // A timing overrun overrides everything: the controller cannot vouch for
    // its own outputs, so it stops until its timing has been clean for a while.
    if (timing_overrun) {
        clean_cycles_needed_ = config_.fault_clear_cycles;
        if (mode_ != ControllerMode::Fault) return change(ControllerMode::Fault, TransitionReason::TimingOverrun);
        return stay();
    }

    switch (mode_) {
        case ControllerMode::Fault:
            if (--clean_cycles_needed_ > 0) return stay();
            return change(ControllerMode::Fallback, TransitionReason::TimingRecovered);

        case ControllerMode::Startup:
            if (have_command && age <= config_.degraded_after_ns) {
                return change(ControllerMode::Normal, TransitionReason::FirstCommand);
            }
            return stay();

        case ControllerMode::Normal:  // step down immediately
            if (stale) return change(ControllerMode::Fallback, TransitionReason::CommandStale);
            if (age > config_.degraded_after_ns) return change(ControllerMode::Degraded, TransitionReason::CommandAging);
            return stay();

        case ControllerMode::Degraded:
            if (stale) return change(ControllerMode::Fallback, TransitionReason::CommandStale);
            if (streak_ >= config_.confirm_commands) {  // step up only on evidence
                return change(ControllerMode::Normal, TransitionReason::CommandFresh);
            }
            return stay();

        case ControllerMode::Fallback:
            if (streak_ >= config_.confirm_commands) {  // a stale or lone command never restarts motion
                streak_ = 0;  // RECOVERY must build its own streak
                return change(ControllerMode::Recovery, TransitionReason::CommandsResumed);
            }
            return stay();

        case ControllerMode::Recovery:
            if (stale) return change(ControllerMode::Fallback, TransitionReason::RecoveryInterrupted);
            if (streak_ >= config_.recovery_commands) {
                return change(ControllerMode::Normal, TransitionReason::RecoveryComplete);
            }
            return stay();
    }
    return stay();
}

const char* mode_name(ControllerMode mode) {
    switch (mode) {
        case ControllerMode::Startup:  return "STARTUP";
        case ControllerMode::Normal:   return "NORMAL";
        case ControllerMode::Degraded: return "DEGRADED";
        case ControllerMode::Fallback: return "FALLBACK";
        case ControllerMode::Fault:    return "FAULT";
        case ControllerMode::Recovery: return "RECOVERY";
    }
    return "?";
}

const char* reason_name(TransitionReason reason) {
    switch (reason) {
        case TransitionReason::None:                return "-";
        case TransitionReason::FirstCommand:        return "first command";
        case TransitionReason::CommandAging:        return "command aging";
        case TransitionReason::CommandFresh:        return "healthy stream confirmed";
        case TransitionReason::CommandStale:        return "command stale";
        case TransitionReason::CommandsResumed:     return "healthy stream resumed";
        case TransitionReason::RecoveryComplete:    return "recovery complete";
        case TransitionReason::RecoveryInterrupted: return "recovery interrupted";
        case TransitionReason::TimingOverrun:       return "control loop overran its deadline";
        case TransitionReason::TimingRecovered:     return "timing clean again";
    }
    return "?";
}

}  // namespace edgepilot
