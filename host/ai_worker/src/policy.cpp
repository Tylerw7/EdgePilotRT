#include "ai_worker/policy.hpp"

#include <cmath>

namespace edgepilot::ai {

namespace {
constexpr double kCruiseSpeed = 0.06;  // m/s
constexpr double kTurnSpeed = 0.02;    // m/s while turning
constexpr double kTurnRate = 1.0;      // rad/s
constexpr double kSafeRadius = 1.0;    // m from the arena center
}  // namespace

AICommand decide(const RobotState& state, std::uint32_t sequence) {
    AICommand cmd;
    cmd.sequence = sequence;
    cmd.mode = CommandMode::Drive;

    const double distance_from_center = std::hypot(state.x, state.y);
    if (distance_from_center < kSafeRadius) {
        cmd.linear_velocity = kCruiseSpeed;
        cmd.angular_velocity = 0.0;
        cmd.confidence = 0.9f;
    } else {
        cmd.linear_velocity = kTurnSpeed;
        cmd.angular_velocity = kTurnRate;
        cmd.confidence = 0.6f;
    }
    return cmd;
}

}  // namespace edgepilot::ai
