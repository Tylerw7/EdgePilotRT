#pragma once

#include <cstdint>

namespace edgepilot {

// Robot state reported by the simulator (via the Webots bridge).
struct RobotState {
    std::uint32_t sequence = 0;
    double x = 0.0;                 // m
    double y = 0.0;                 // m
    double heading = 0.0;           // rad
    double linear_velocity = 0.0;   // m/s
    double angular_velocity = 0.0;  // rad/s
};

enum class CommandMode : std::uint8_t {
    Drive = 0,
    Stop = 1,
};

// High-level movement decision produced by the AI worker.
struct AICommand {
    std::uint32_t sequence = 0;
    double linear_velocity = 0.0;   // m/s, desired
    double angular_velocity = 0.0;  // rad/s, desired
    CommandMode mode = CommandMode::Drive;
    float confidence = 1.0f;        // 0..1
};

// Operating modes of the QNX controller's state machine (Phase 6).
enum class ControllerMode : std::uint8_t {
    Startup = 0,
    Normal = 1,
    Degraded = 2,
    Fallback = 3,
    Fault = 4,
    Recovery = 5,
};

// Wheel speeds computed by the QNX controller, sent to the Webots bridge.
struct MotorCommand {
    std::uint32_t sequence = 0;
    double left_wheel_velocity = 0.0;   // rad/s
    double right_wheel_velocity = 0.0;  // rad/s
    ControllerMode mode = ControllerMode::Startup;
};

// Controller health summary, sent about 10 times per second for monitoring
// (dashboard). Never used for any control decision.
struct TelemetryReport {
    std::uint32_t sequence = 0;
    ControllerMode mode = ControllerMode::Startup;
    double command_age_ms = -1.0;          // -1 = no command yet
    double loop_period_ms = 0.0;           // average interval over the report window
    double jitter_max_us = 0.0;            // max |interval - period| over the window
    double exec_max_us = 0.0;              // max control-cycle execution time over the window
    double wake_latency_max_us = 0.0;      // max wake-up latency over the window
    std::uint32_t deadline_misses = 0;     // total since start
    std::uint32_t commands_accepted = 0;   // total AI commands accepted since start
};

// The on-the-wire byte format is defined in wire.hpp. Never send these
// structs over the network as raw memory.

}  // namespace edgepilot
