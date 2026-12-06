#pragma once

#include <cstdint>

#include "edgepilot/messages.hpp"
#include "edgepilot/triple_buffer.hpp"
#include "edgepilot/udp_socket.hpp"

namespace edgepilot {

struct ReceivedCommand {
    AICommand command;
    std::int64_t received_at_ns = 0;  // QNX CLOCK_MONOTONIC time of arrival (never the sender's clock)
    net::Endpoint sender;             // where motor commands should be sent
    bool valid = false;
};

// Latest-command hand-over: receive thread (the single writer) -> control loop
// (the single reader). Wait-free on both sides, so the control loop can never
// be held up by the receive thread (no priority inversion).
class CommandMailbox {
public:
    void publish(const ReceivedCommand& rc) { buffer_.write(rc); }
    bool latest(ReceivedCommand& out) { return buffer_.read(out); }  // control thread only

private:
    rt::TripleBuffer<ReceivedCommand> buffer_;
};

}  // namespace edgepilot
