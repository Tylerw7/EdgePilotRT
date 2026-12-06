#include "motor_transmitter.hpp"

#include "edgepilot/wire.hpp"
#include "rt_scheduling.hpp"

namespace edgepilot {

MotorTransmitter::MotorTransmitter(net::UdpSocket& socket, OutputBuffer& outputs, std::int64_t period_ns,
                                   int fifo_priority)
    : socket_(socket), outputs_(outputs), period_ns_(period_ns), fifo_priority_(fifo_priority) {}

MotorTransmitter::~MotorTransmitter() { stop(); }

void MotorTransmitter::start() {
    if (running_.exchange(true)) return;
    thread_ = std::thread(&MotorTransmitter::run, this);
}

void MotorTransmitter::stop() {
    running_ = false;
    if (thread_.joinable()) thread_.join();
}

void MotorTransmitter::run() {
    rt::configure_current_thread("transmit", fifo_priority_);

    std::uint8_t buffer[wire::kMaxMessageSize];
    OutputFrame frame;
    std::int64_t next = rt::now_ns();

    while (running_) {
        next += period_ns_;
        rt::sleep_until_ns(next);
        if (!outputs_.read(frame)) continue;  // nothing new since the last send
        if (!frame.valid || !frame.peer.valid) continue;

        const std::size_t n = wire::encode(frame.motor, buffer, sizeof buffer);
        if (socket_.send_to(buffer, n, frame.peer)) {
            ++sent_;
        } else {
            ++failures_;
        }
    }
}

}  // namespace edgepilot
