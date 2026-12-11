#pragma once

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <string>
#include <thread>
#include <vector>

#include "cycle_sample.hpp"
#include "motor_transmitter.hpp"

namespace edgepilot {

class CommandReceiver;
class MotorTransmitter;

struct TelemetryConfig {
    std::int64_t period_ns = 10'000'000;
    std::string csv_path;   // empty = no CSV
    int fifo_priority = 0;  // 0 = OS default (telemetry is never real-time critical)
};

// Consumes the control loop's timing samples from the lock-free ring, prints a
// status line every second plus mode changes, optionally writes every sample
// to CSV, and prints a summary at the end. It may fall behind; the control loop
// never waits for it (samples are dropped and counted instead).
class Telemetry {
public:
    Telemetry(const TelemetryConfig& config, SampleRing& ring, const CommandReceiver& receiver,
              const MotorTransmitter& transmitter, TelemetryOut& reports);
    ~Telemetry();

    void start();
    void stop();  // drains the remaining samples, then prints the summary

private:
    struct Window {
        std::uint64_t cycles = 0, intervals = 0, misses = 0;
        std::int64_t interval_sum = 0;
        std::int64_t jitter_min = std::numeric_limits<std::int64_t>::max();
        std::int64_t jitter_max = std::numeric_limits<std::int64_t>::min();
        std::int64_t wake_max = 0, exec_sum = 0, exec_max = 0;
        std::int64_t last_age = -1;
        ControllerMode mode = ControllerMode::Startup;
    };

    void run();
    void drain();
    void consume(const CycleSample& s);
    void print_window(std::int64_t at_ns);
    void print_summary();

    TelemetryConfig config_;
    SampleRing& ring_;
    const CommandReceiver& receiver_;
    const MotorTransmitter& transmitter_;
    TelemetryOut& reports_;  // health summaries for the dashboard
    std::uint64_t total_misses_ = 0;
    std::uint32_t report_sequence_ = 0;

    std::atomic<bool> running_{false};
    std::thread thread_;
    std::FILE* csv_ = nullptr;

    std::vector<CycleSample> all_;  // full history for the summary (telemetry thread only)
    Window window_;
    std::int64_t window_start_ns_ = -1;
    bool has_mode_ = false;
    ControllerMode previous_mode_ = ControllerMode::Startup;
};

}  // namespace edgepilot
