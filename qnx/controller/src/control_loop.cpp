#include "control_loop.hpp"

#include <algorithm>

#include "rt_scheduling.hpp"

namespace edgepilot {

namespace {
// e-puck geometry
constexpr double kWheelRadius = 0.0205;  // m
constexpr double kAxleLength = 0.052;    // m
constexpr double kMaxWheelSpeed = 6.28;  // rad/s
}  // namespace

MotorCommand compute_motor_command(const AICommand& cmd, std::uint32_t sequence, ControllerMode mode,
                                   double speed_scale) {
    MotorCommand out;
    out.sequence = sequence;
    out.mode = mode;
    if (speed_scale > 0.0 && cmd.mode == CommandMode::Drive) {
        const double left = (cmd.linear_velocity - cmd.angular_velocity * kAxleLength / 2.0) / kWheelRadius;
        const double right = (cmd.linear_velocity + cmd.angular_velocity * kAxleLength / 2.0) / kWheelRadius;
        out.left_wheel_velocity = std::clamp(left * speed_scale, -kMaxWheelSpeed, kMaxWheelSpeed);
        out.right_wheel_velocity = std::clamp(right * speed_scale, -kMaxWheelSpeed, kMaxWheelSpeed);
    }
    return out;  // speed_scale 0 or a STOP command: wheels stay at 0
}

ControlLoop::ControlLoop(const ControlConfig& config, CommandMailbox& commands, StateMailbox& states,
                         OutputBuffer& outputs, SampleRing& samples, const std::atomic<bool>& stop)
    : config_(config), commands_(commands), states_(states), outputs_(outputs), samples_(samples), stop_(stop) {}

void ControlLoop::run() {
    rt::configure_current_thread("control", config_.fifo_priority);

    const std::int64_t period = config_.period_ns;
    const std::int64_t origin = rt::now_ns() + period;  // first scheduled wake-up
    std::int64_t scheduled = origin;
    std::int64_t previous_wake = 0;
    std::uint64_t cycle = 0;
    std::uint32_t motor_sequence = 0;
    bool overran_last_cycle = false;
    ReceivedCommand latest;  // this thread's private copies
    ReceivedState robot;
    ModeStateMachine modes(config_.modes);

    while (!stop_.load(std::memory_order_relaxed)) {
        // Wait for the next ABSOLUTE deadline (no drift).
        rt::sleep_until_ns(scheduled);
        const std::int64_t wake = rt::now_ns();

        // 1. Inputs (wait-free): newest AI command and newest robot state.
        const bool new_command = commands_.latest(latest);
        states_.latest(robot);
        const std::int64_t age = latest.valid ? wake - latest.received_at_ns : -1;

        // 2. Mode: the watchdog state machine (QNX clock only, no AI involvement).
        const ModeDecision decision = modes.update(age, new_command, overran_last_cycle);

        // 3. Outputs: scaled wheel speeds. They go to the Webots bridge (the robot
        //    state sender) if it is connected, otherwise back to the AI sender.
        //    Because QNX keeps sending even when the AI is silent, a FALLBACK
        //    stop reaches the robot without any help from the AI.
        OutputFrame frame;
        frame.motor = compute_motor_command(latest.command, ++motor_sequence, decision.mode, decision.speed_scale);
        frame.peer = robot.valid ? robot.sender : latest.sender;
        frame.valid = frame.peer.valid;
        outputs_.write(frame);

        // 4. Timing sample.
        const std::int64_t done = rt::now_ns();
        CycleSample sample;
        sample.cycle = cycle;
        sample.scheduled_ns = scheduled - origin;
        sample.wake_latency_ns = wake - scheduled;
        sample.interval_ns = (cycle == 0) ? 0 : wake - previous_wake;
        sample.exec_ns = done - wake;
        sample.command_age_ns = age;
        sample.mode = decision.mode;
        sample.transition = decision.transition;
        sample.deadline_miss = done > scheduled + period;

        // Next deadline. On overrun, skip the missed periods instead of bursting.
        scheduled += period;
        if (done >= scheduled) {
            const std::int64_t skip = (done - scheduled) / period + 1;
            scheduled += skip * period;
            sample.skipped_periods = static_cast<std::uint32_t>(skip);
        }
        overran_last_cycle = sample.deadline_miss;

        samples_.push(sample);  // never blocks; dropped and counted if telemetry is behind
        previous_wake = wake;
        ++cycle;
    }
}

}  // namespace edgepilot
