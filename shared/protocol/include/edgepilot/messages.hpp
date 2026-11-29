#pragma once

#include <cstdint>

namespace edgepilot {

// Robot state reported by the simulator (via the Webots bridge, later).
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
// Note: the on-the-wire format is defined separately in Phase 4;
// never send these structs over the network as raw bytes.
struct AICommand {
    std::uint32_t sequence = 0;
    double linear_velocity = 0.0;   // m/s, desired
    double angular_velocity = 0.0;  // rad/s, desired
    CommandMode mode = CommandMode::Drive;
    float confidence = 1.0f;        // 0..1
};

}  // namespace edgepilot
