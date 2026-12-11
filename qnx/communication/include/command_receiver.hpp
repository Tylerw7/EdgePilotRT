#pragma once

#include <atomic>
#include <cstdint>
#include <thread>

#include "command_mailbox.hpp"
#include "edgepilot/udp_socket.hpp"

namespace edgepilot {

// Background thread: receives datagrams, validates them and publishes:
//   AICommand  (from the AI worker)    -> CommandMailbox
//   RobotState (from the Webots bridge) -> StateMailbox
class CommandReceiver {
public:
    struct Stats {
        std::uint64_t accepted;          // valid AI commands
        std::uint64_t rejected_invalid;  // failed decode (garbage, wrong version, NaN...)
        std::uint64_t rejected_old;      // duplicate / out-of-order command sequence
        std::uint64_t resyncs;           // AI restart detected
        std::uint64_t socket_errors;
        std::uint64_t states;            // valid robot states from the bridge
    };

    CommandReceiver(net::UdpSocket& socket, CommandMailbox& commands, StateMailbox& states,
                    std::int64_t stale_after_ns, int fifo_priority);
    ~CommandReceiver();

    void start();
    void stop();
    Stats stats() const;

private:
    void run();

    net::UdpSocket& socket_;
    CommandMailbox& commands_;
    StateMailbox& states_;
    const std::int64_t stale_after_ns_;
    const int fifo_priority_;

    std::atomic<bool> running_{false};
    std::thread thread_;
    std::atomic<std::uint64_t> accepted_{0}, rejected_invalid_{0}, rejected_old_{0}, resyncs_{0},
        socket_errors_{0}, state_count_{0};
};

}  // namespace edgepilot
