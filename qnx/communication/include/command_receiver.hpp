#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <mutex>
#include <thread>

#include "command_mailbox.hpp"
#include "edgepilot/udp_socket.hpp"

namespace edgepilot {

// Background thread: receives AICommand datagrams, validates them and
// publishes the newest valid one to the mailbox. Never touches the control loop.
class CommandReceiver {
public:
    struct Stats {
        std::uint64_t accepted;
        std::uint64_t rejected_invalid;  // failed decode (garbage, wrong version, NaN...)
        std::uint64_t rejected_old;      // duplicate / out-of-order sequence
        std::uint64_t resyncs;           // sender restart detected
        std::uint64_t socket_errors;
    };

    CommandReceiver(net::UdpSocket& socket, CommandMailbox& mailbox,
                    std::chrono::milliseconds stale_after);
    ~CommandReceiver();

    void start();
    void stop();  // waits for the thread to finish

    net::Endpoint peer() const;  // last valid sender: where motor commands go
    Stats stats() const;

private:
    void run();

    net::UdpSocket& socket_;
    CommandMailbox& mailbox_;
    const std::chrono::milliseconds stale_after_;

    std::atomic<bool> running_{false};
    std::thread thread_;

    mutable std::mutex peer_mutex_;
    net::Endpoint peer_;

    std::atomic<std::uint64_t> accepted_{0}, rejected_invalid_{0}, rejected_old_{0},
        resyncs_{0}, socket_errors_{0};
};

}  // namespace edgepilot
