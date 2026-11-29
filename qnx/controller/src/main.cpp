// EdgePilot RT - QNX controller (Phase 4: communication).
// Receives AI commands over UDP, applies a freshness check, computes wheel
// speeds and sends MotorCommands back to the sender every 10 ms.
//
// Not yet real-time: Phase 5 adds SCHED_FIFO priorities, timing measurements
// and moves logging/transmission out of the control loop.

#include <sys/utsname.h>

#include <algorithm>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <string_view>
#include <thread>

#include "command_mailbox.hpp"
#include "command_receiver.hpp"
#include "edgepilot/messages.hpp"
#include "edgepilot/protocol_version.hpp"
#include "edgepilot/udp_socket.hpp"
#include "edgepilot/wire.hpp"

using namespace std::chrono_literals;
using edgepilot::AICommand;
using edgepilot::ControllerMode;
using edgepilot::MotorCommand;

namespace {

volatile std::sig_atomic_t g_stop_requested = 0;
void on_signal(int) { g_stop_requested = 1; }

// e-puck geometry, used to turn (linear, angular) velocity into wheel speeds.
constexpr double kWheelRadius = 0.0205;  // m
constexpr double kAxleLength = 0.052;    // m
constexpr double kMaxWheelSpeed = 6.28;  // rad/s

struct Options {
    std::uint16_t port = 5600;
    int duration_s = 0;    // 0 = until Ctrl+C
    int timeout_ms = 250;  // command older than this -> FALLBACK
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
        } else {
            std::fprintf(stderr, "Usage: edgepilot_controller [--port N] [--duration S] [--timeout-ms MS]\n");
            return false;
        }
    }
    return true;
}

const char* mode_name(ControllerMode mode) {
    switch (mode) {
        case ControllerMode::Startup:  return "STARTUP";
        case ControllerMode::Normal:   return "NORMAL";
        case ControllerMode::Degraded: return "DEGRADED";
        case ControllerMode::Fallback: return "FALLBACK";
        case ControllerMode::Fault:    return "FAULT";
        case ControllerMode::Recovery: return "RECOVERY";
    }
    return "?";
}

// Differential-drive inverse kinematics: body velocity -> wheel speeds.
MotorCommand compute_motor_command(const AICommand& cmd, std::uint32_t sequence, ControllerMode mode) {
    MotorCommand out;
    out.sequence = sequence;
    out.mode = mode;
    if (mode == ControllerMode::Normal && cmd.mode == edgepilot::CommandMode::Drive) {
        const double left = (cmd.linear_velocity - cmd.angular_velocity * kAxleLength / 2.0) / kWheelRadius;
        const double right = (cmd.linear_velocity + cmd.angular_velocity * kAxleLength / 2.0) / kWheelRadius;
        out.left_wheel_velocity = std::clamp(left, -kMaxWheelSpeed, kMaxWheelSpeed);
        out.right_wheel_velocity = std::clamp(right, -kMaxWheelSpeed, kMaxWheelSpeed);
    }
    // Any other mode: wheels stay at 0 (safe stop).
    return out;
}

unsigned long long u(std::uint64_t v) { return static_cast<unsigned long long>(v); }

}  // namespace

int main(int argc, char** argv) {
    Options opt;
    if (!parse_args(argc, argv, opt)) return 2;
    std::signal(SIGINT, on_signal);
    std::signal(SIGTERM, on_signal);

    utsname info{};
    uname(&info);
    std::printf("EdgePilot RT controller (protocol v%d) on %s %s (%s)\n",
                edgepilot::kProtocolVersion, info.sysname, info.release, info.machine);
    std::printf("listening on UDP %u, command timeout %d ms\n", opt.port, opt.timeout_ms);
    std::fflush(stdout);

    edgepilot::net::UdpSocket socket;
    if (!socket.open() || !socket.bind_any(opt.port) || !socket.set_receive_timeout_ms(100)) {
        std::perror("socket setup failed");
        return 1;
    }

    edgepilot::CommandMailbox mailbox;
    edgepilot::CommandReceiver receiver(socket, mailbox, std::chrono::milliseconds(opt.timeout_ms));
    receiver.start();

    using Clock = edgepilot::MonoClock;
    constexpr auto kPeriod = 10ms;  // 100 Hz target
    const auto start = Clock::now();
    auto next_cycle = start;
    auto last_report = start;

    ControllerMode mode = ControllerMode::Startup;
    std::uint32_t motor_sequence = 0;
    std::uint64_t cycles = 0, sent = 0;
    std::uint8_t out[edgepilot::wire::kMaxMessageSize];

    while (!g_stop_requested) {
        // Absolute deadlines: each cycle is scheduled from the previous
        // deadline, not from "now", so small delays don't accumulate (drift).
        next_cycle += kPeriod;
        const auto now = Clock::now();
        if (opt.duration_s > 0 && now - start >= std::chrono::seconds(opt.duration_s)) break;

        // 1. Read the latest command and judge its freshness (QNX clock only).
        const edgepilot::ReceivedCommand latest = mailbox.latest();
        const auto age = now - latest.received_at;
        const bool fresh = latest.valid && age <= std::chrono::milliseconds(opt.timeout_ms);
        const ControllerMode new_mode =
            fresh ? ControllerMode::Normal : (latest.valid ? ControllerMode::Fallback : ControllerMode::Startup);

        if (new_mode != mode) {
            std::printf("mode %s -> %s (command age %lld ms)\n", mode_name(mode), mode_name(new_mode),
                        latest.valid ? static_cast<long long>(
                                           std::chrono::duration_cast<std::chrono::milliseconds>(age).count())
                                     : -1LL);
            std::fflush(stdout);
            mode = new_mode;
        }

        // 2. Compute outputs and send them to whoever sent the last valid command.
        const MotorCommand motor = compute_motor_command(latest.command, ++motor_sequence, mode);
        const edgepilot::net::Endpoint peer = receiver.peer();
        if (peer.valid) {
            const std::size_t n = edgepilot::wire::encode(motor, out, sizeof out);
            if (socket.send_to(out, n, peer)) ++sent;
        }
        ++cycles;

        // 3. Once-per-second status (moves to a logging thread in Phase 5).
        if (now - last_report >= 1s) {
            last_report = now;
            const auto s = receiver.stats();
            std::printf("[%3llds] mode=%-8s cycles=%llu accepted=%llu bad=%llu old=%llu resync=%llu sent=%llu peer=%s\n",
                        static_cast<long long>(std::chrono::duration_cast<std::chrono::seconds>(now - start).count()),
                        mode_name(mode), u(cycles), u(s.accepted), u(s.rejected_invalid), u(s.rejected_old),
                        u(s.resyncs), u(sent), peer.valid ? peer.to_string().c_str() : "none");
            std::fflush(stdout);
        }

        std::this_thread::sleep_until(next_cycle);
    }

    receiver.stop();
    const auto s = receiver.stats();
    std::printf("\n--- summary ---\ncycles=%llu accepted=%llu rejected_invalid=%llu rejected_old=%llu resyncs=%llu "
                "socket_errors=%llu motor_sent=%llu\n",
                u(cycles), u(s.accepted), u(s.rejected_invalid), u(s.rejected_old), u(s.resyncs),
                u(s.socket_errors), u(sent));
    return 0;
}
