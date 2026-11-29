#pragma once

#include <cstdint>

#include "edgepilot/messages.hpp"

namespace edgepilot::ai {

// A deliberately simple "AI": drive forward, and turn when the robot
// gets too far from the center of the arena.
AICommand decide(const RobotState& state, std::uint32_t sequence);

}  // namespace edgepilot::ai
