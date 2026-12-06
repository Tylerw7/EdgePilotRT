#pragma once

#include <atomic>
#include <cstdint>
#include <thread>

#include "edgepilot/messages.hpp"
#include "edgepilot/triple_buffer.hpp"
#include "edgepilot/udp_socket.hpp"

namespace edgepilot {

// What the control loop publishes each cycle.
struct OutputFrame {
    MotorCommand motor;
    net::Endpoint peer;  // last valid command sender
    bool valid = false;
};
using OutputBuffer = rt::TripleBuffer<OutputFrame>;

// Sends the controller's newest MotorCommand over UDP, OUTSIDE the control
// loop. On QNX, socket calls are serviced by the io-sock network manager (a
// separate process), so network I/O is kept away from the real-time thread.
class MotorTransmitter {
public:
    MotorTransmitter(net::UdpSocket& socket, OutputBuffer& outputs, std::int64_t period_ns, int fifo_priority);
    ~MotorTransmitter();

    void start();
    void stop();
    std::uint64_t sent() const { return sent_.load(); }
    std::uint64_t failures() const { return failures_.load(); }

private:
    void run();

    net::UdpSocket& socket_;
    OutputBuffer& outputs_;
    const std::int64_t period_ns_;
    const int fifo_priority_;

    std::atomic<bool> running_{false};
    std::thread thread_;
    std::atomic<std::uint64_t> sent_{0}, failures_{0};
};

}  // namespace edgepilot
