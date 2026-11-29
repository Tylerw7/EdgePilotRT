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

// The on-the-wire byte format is defined in wire.hpp. Never send these
// structs over the network as raw memory.

}  // namespace edgepilot
