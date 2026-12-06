#pragma once

#include <atomic>
#include <cstdint>
#include <thread>

#include "command_mailbox.hpp"
#include "edgepilot/udp_socket.hpp"

namespace edgepilot {

// Background thread: receives AICommand datagrams, validates them and
// publishes the newest valid one to the mailbox.
class CommandReceiver {
public:
    struct Stats {
        std::uint64_t accepted;
        std::uint64_t rejected_invalid;  // failed decode (garbage, wrong version, NaN...)
        std::uint64_t rejected_old;      // duplicate / out-of-order sequence
        std::uint64_t resyncs;           // sender restart detected
        std::uint64_t socket_errors;
    };

    CommandReceiver(net::UdpSocket& socket, CommandMailbox& mailbox, std::int64_t stale_after_ns,
                    int fifo_priority);
    ~CommandReceiver();

    void start();
    void stop();  // waits for the thread to finish (within one receive timeout)
    Stats stats() const;

private:
    void run();

    net::UdpSocket& socket_;
    CommandMailbox& mailbox_;
    const std::int64_t stale_after_ns_;
    const int fifo_priority_;

    std::atomic<bool> running_{false};
    std::thread thread_;
    std::atomic<std::uint64_t> accepted_{0}, rejected_invalid_{0}, rejected_old_{0}, resyncs_{0},
        socket_errors_{0};
};

}  // namespace edgepilot
