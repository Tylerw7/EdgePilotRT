#pragma once

namespace edgepilot {

// Bumped whenever the wire format changes, so both sides can reject
// messages from an incompatible version.
inline constexpr int kProtocolVersion = 1;

}  // namespace edgepilot
