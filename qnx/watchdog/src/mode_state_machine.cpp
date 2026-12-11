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

        case ControllerMode::Normal:
            if (stale) return change(ControllerMode::Fallback, TransitionReason::CommandStale);
            if (age > config_.degraded_after_ns) return change(ControllerMode::Degraded, TransitionReason::CommandAging);
            return stay();

        case ControllerMode::Degraded:
            if (stale) return change(ControllerMode::Fallback, TransitionReason::CommandStale);
            if (age <= config_.normal_below_ns) return change(ControllerMode::Normal, TransitionReason::CommandFresh);
            return stay();

        case ControllerMode::Fallback:
            // Only a NEW, fresh command starts recovery; a stale one never does.
            if (new_command && !stale && age <= config_.degraded_after_ns) {
                fresh_in_a_row_ = 1;
                return change(ControllerMode::Recovery, TransitionReason::CommandsResumed);
            }
            return stay();

        case ControllerMode::Recovery:
            if (stale) return change(ControllerMode::Fallback, TransitionReason::RecoveryInterrupted);
            if (new_command && ++fresh_in_a_row_ >= config_.recovery_commands) {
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
        case TransitionReason::CommandFresh:        return "commands fresh again";
        case TransitionReason::CommandStale:        return "command stale";
        case TransitionReason::CommandsResumed:     return "commands resumed";
        case TransitionReason::RecoveryComplete:    return "recovery complete";
        case TransitionReason::RecoveryInterrupted: return "recovery interrupted";
        case TransitionReason::TimingOverrun:       return "control loop overran its deadline";
        case TransitionReason::TimingRecovered:     return "timing clean again";
    }
    return "?";
}

}  // namespace edgepilot
