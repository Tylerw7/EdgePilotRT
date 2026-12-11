#pragma once

#include <cstdint>

#include "edgepilot/messages.hpp"
#include "edgepilot/triple_buffer.hpp"
#include "edgepilot/udp_socket.hpp"

namespace edgepilot {

struct ReceivedCommand {
    AICommand command;
    std::int64_t received_at_ns = 0;  // QNX CLOCK_MONOTONIC time of arrival (never the sender's clock)
    net::Endpoint sender;             // the AI worker
    bool valid = false;
};

struct ReceivedState {
    RobotState state;
    std::int64_t received_at_ns = 0;
    net::Endpoint sender;  // the Webots bridge: motor commands go here
    bool valid = false;
};

// Latest-value hand-overs: receive thread (single writer) -> control loop
// (single reader). Wait-free on both sides (no priority inversion).
class CommandMailbox {
public:
    void publish(const ReceivedCommand& rc) { buffer_.write(rc); }
    bool latest(ReceivedCommand& out) { return buffer_.read(out); }  // control thread only

private:
    rt::TripleBuffer<ReceivedCommand> buffer_;
};

class StateMailbox {
public:
    void publish(const ReceivedState& rs) { buffer_.write(rs); }
    bool latest(ReceivedState& out) { return buffer_.read(out); }  // control thread only

private:
    rt::TripleBuffer<ReceivedState> buffer_;
};

}  // namespace edgepilot
