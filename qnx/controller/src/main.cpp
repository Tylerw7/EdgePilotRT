// EdgePilot RT - QNX controller (Phase 5: real-time).
//
// Threads (highest priority first):
//   control   SCHED_FIFO P      periodic 100 Hz loop (control_loop.cpp)
//   receive   SCHED_FIFO P-20   UDP AICommands -> mailbox
//   transmit  SCHED_FIFO P-25   outputs -> UDP MotorCommands
//   telemetry OS default        statistics, printing, CSV
// With --rt-priority 0 every thread keeps the OS default (baseline).

#include <sys/utsname.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <string_view>
#include <thread>

#include "command_mailbox.hpp"
#include "command_receiver.hpp"
#include "control_loop.hpp"
#include "cycle_sample.hpp"
#include "edgepilot/protocol_version.hpp"
#include "edgepilot/udp_socket.hpp"
#include "motor_transmitter.hpp"
#include "rt_scheduling.hpp"
#include "telemetry.hpp"

namespace {

volatile std::sig_atomic_t g_stop_requested = 0;
void on_signal(int) { g_stop_requested = 1; }

struct Options {
    std::uint16_t port = 5600;
    int duration_s = 0;    // 0 = until Ctrl+C
    int timeout_ms = 250;  // command older than this -> FALLBACK
    int rt_priority = 50;  // control thread SCHED_FIFO priority; 0 = OS default for all threads
    std::string csv_path;  // optional per-cycle CSV
};

bool parse_args(int argc, char** argv, Options& opt) {
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg = argv[i];
        if (arg == "--port" && i + 1 < argc) {
            opt.port = static_cast<std::uint16_t>(std::atoi(argv[++i]));
        } else if (arg == "--duration" && i + 1 < argc) {
            opt.duration_s = std::atoi(argv[++i]);
        } else if (arg == "--timeout-ms" && i + 1 < argc) {
            opt.timeout_ms = std::atoi(argv[++i]);
        } else if (arg == "--rt-priority" && i + 1 < argc) {
            opt.rt_priority = std::atoi(argv[++i]);
        } else if (arg == "--csv" && i + 1 < argc) {
            opt.csv_path = argv[++i];
        } else {
            std::fprintf(stderr,
                         "Usage: edgepilot_controller [--port N] [--duration S] [--timeout-ms MS]\n"
                         "                            [--rt-priority P (0 = OS default)] [--csv FILE]\n");
            return false;
        }
    }
    return true;
}

// Keeps the priority order control > receive > transmit, or 0 (OS default) in baseline mode.
int below(int base, int offset) { return base > 0 ? std::max(1, base - offset) : 0; }

}  // namespace

int main(int argc, char** argv) {
    Options opt;
    if (!parse_args(argc, argv, opt)) return 2;
    std::signal(SIGINT, on_signal);
    std::signal(SIGTERM, on_signal);

    utsname info{};
    uname(&info);
    std::printf("EdgePilot RT controller (protocol v%d) on %s %s (%s)\n", edgepilot::kProtocolVersion,
                info.sysname, info.release, info.machine);
    std::printf("UDP port %u | period 10 ms | command timeout %d ms | scheduling: %s\n", opt.port, opt.timeout_ms,
                opt.rt_priority > 0 ? "real-time (SCHED_FIFO)" : "BASELINE (OS default)");
    const int mem_err = edgepilot::rt::lock_all_memory();
    std::printf("mlockall: %s\n", mem_err == 0 ? "ok" : std::strerror(mem_err));
    std::fflush(stdout);

    edgepilot::net::UdpSocket socket;
    if (!socket.open() || !socket.bind_any(opt.port) || !socket.set_receive_timeout_ms(100)) {
        std::perror("socket setup failed");
        return 1;
    }

    // Everything the loop touches is created here, before the loop starts.
    edgepilot::CommandMailbox mailbox;
    edgepilot::StateMailbox robot_states;
    edgepilot::OutputBuffer outputs;
    edgepilot::TelemetryOut telemetry_reports;
    auto samples = std::make_unique<edgepilot::SampleRing>();  // large: lives on the heap
    std::atomic<bool> stop{false};

    edgepilot::ControlConfig control_cfg;
    control_cfg.modes.stale_after_ns = static_cast<std::int64_t>(opt.timeout_ms) * 1'000'000;
    control_cfg.fifo_priority = opt.rt_priority;

    edgepilot::CommandReceiver receiver(socket, mailbox, robot_states, control_cfg.modes.stale_after_ns, below(opt.rt_priority, 20));
    edgepilot::MotorTransmitter transmitter(socket, outputs, telemetry_reports, control_cfg.period_ns, below(opt.rt_priority, 25));

    edgepilot::TelemetryConfig telemetry_cfg;
    telemetry_cfg.period_ns = control_cfg.period_ns;
    telemetry_cfg.csv_path = opt.csv_path;
    edgepilot::Telemetry telemetry(telemetry_cfg, *samples, receiver, transmitter, telemetry_reports);

    edgepilot::ControlLoop loop(control_cfg, mailbox, robot_states, outputs, *samples, stop);

    receiver.start();
    transmitter.start();
    telemetry.start();
    std::thread control_thread(&edgepilot::ControlLoop::run, &loop);

    // The main thread only waits for Ctrl+C or the duration to pass.
    const auto start = std::chrono::steady_clock::now();
    while (!g_stop_requested) {
        if (opt.duration_s > 0 && std::chrono::steady_clock::now() - start >= std::chrono::seconds(opt.duration_s)) {
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }

    // Orderly shutdown: control loop first, then I/O threads, then the summary.
    stop = true;
    control_thread.join();
    transmitter.stop();
    receiver.stop();
    telemetry.stop();
    return 0;
}
