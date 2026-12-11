// EdgePilot RT - AI worker.
// Repeatedly: read robot state -> simulate slow AI work -> produce a command.
// With --target, commands are sent over UDP to the QNX controller, and its
// MotorCommand replies are read back (without ever blocking).
// The robot state still comes from a built-in stand-in robot; Phase 7
// replaces it with real data from Webots.

#include <algorithm>
#include <chrono>
#include <cmath>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <thread>

#include "ai_worker/policy.hpp"
#include "ai_worker/workload.hpp"
#include "edgepilot/messages.hpp"
#include "edgepilot/protocol_version.hpp"
#include "edgepilot/udp_socket.hpp"
#include "edgepilot/wire.hpp"

using namespace std::chrono_literals;
using edgepilot::AICommand;
using edgepilot::ControllerMode;
using edgepilot::MotorCommand;
using edgepilot::RobotState;
using edgepilot::ai::Profile;
namespace net = edgepilot::net;
namespace wire = edgepilot::wire;

namespace {

volatile std::sig_atomic_t g_stop_requested = 0;
void on_signal(int) { g_stop_requested = 1; }

struct Options {
    Profile profile = Profile::Normal;
    bool burn_cpu = false;
    int duration_s = 0;    // 0 = run until Ctrl+C
    unsigned seed = 42;    // fixed seed = repeatable runs
    std::string target_ip; // empty = don't send
    std::uint16_t target_port = 5600;
    bool quiet = false;
    std::uint16_t state_port = 0;  // 0 = use the built-in fake robot
    std::uint16_t dashboard_port = 0;  // 0 = off
};

void print_usage() {
    std::fprintf(stderr,
        "Usage: edgepilot_ai_worker [--profile fast|normal|slow|overloaded|unavailable]\n"
        "                           [--cpu] [--duration SECONDS] [--seed N]\n"
        "                           [--target IP[:PORT]] [--quiet] [--state-port N] [--dashboard-port N]\n"
        "  --cpu       burn CPU during processing instead of sleeping\n"
        "  --target    send commands to the QNX controller over UDP (default port 5600)\n"
        "  --quiet     print one status line per second instead of every command\n"
        "  --state-port  read RobotState from the Webots bridge on 127.0.0.1:N\n");
}

bool parse_target(std::string_view text, Options& opt) {
    const auto colon = text.find(':');
    if (colon == std::string_view::npos) {
        opt.target_ip = std::string(text);
        return true;
    }
    opt.target_ip = std::string(text.substr(0, colon));
    const int port = std::atoi(std::string(text.substr(colon + 1)).c_str());
    if (port <= 0 || port > 65535) return false;
    opt.target_port = static_cast<std::uint16_t>(port);
    return true;
}

std::optional<Options> parse_args(int argc, char** argv) {
    Options opt;
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg = argv[i];
        if (arg == "--profile" && i + 1 < argc) {
            const auto profile = edgepilot::ai::parse_profile(argv[++i]);
            if (!profile) return std::nullopt;
            opt.profile = *profile;
        } else if (arg == "--cpu") {
            opt.burn_cpu = true;
        } else if (arg == "--duration" && i + 1 < argc) {
            opt.duration_s = std::atoi(argv[++i]);
        } else if (arg == "--seed" && i + 1 < argc) {
            opt.seed = static_cast<unsigned>(std::strtoul(argv[++i], nullptr, 10));
        } else if (arg == "--target" && i + 1 < argc) {
            if (!parse_target(argv[++i], opt)) return std::nullopt;
        } else if (arg == "--quiet") {
            opt.quiet = true;
        } else if (arg == "--state-port" && i + 1 < argc) {
            opt.state_port = static_cast<std::uint16_t>(std::atoi(argv[++i]));
        } else if (arg == "--dashboard-port" && i + 1 < argc) {
            opt.dashboard_port = static_cast<std::uint16_t>(std::atoi(argv[++i]));
        } else {
            return std::nullopt;
        }
    }
    return opt;
}

const char* controller_mode_name(ControllerMode mode) {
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

struct ReplyStats {
    std::uint64_t received = 0;
    std::uint64_t invalid = 0;
    MotorCommand last;
    bool have_last = false;
};

// Reads every MotorCommand reply that is already waiting, then returns
// immediately. The socket is non-blocking, so this never waits.
void drain_replies(net::UdpSocket& socket, ReplyStats& stats) {
    std::uint8_t buffer[wire::kMaxMessageSize];
    for (;;) {
        net::Endpoint from;
        const long n = socket.receive(buffer, sizeof buffer, from);
        if (n <= 0) return;
        MotorCommand reply;
        if (wire::decode(buffer, static_cast<std::size_t>(n), reply) == wire::DecodeResult::Ok) {
            ++stats.received;
            stats.last = reply;
            stats.have_last = true;
        } else {
            ++stats.invalid;
        }
    }
}

// Reads every RobotState already waiting from the Webots bridge; keeps the newest.
void drain_states(net::UdpSocket& socket, RobotState& latest, bool& have_state, std::uint64_t& count) {
    std::uint8_t buffer[wire::kMaxMessageSize];
    for (;;) {
        net::Endpoint from;
        const long n = socket.receive(buffer, sizeof buffer, from);
        if (n <= 0) return;
        RobotState state;
        if (wire::decode(buffer, static_cast<std::size_t>(n), state) == wire::DecodeResult::Ok) {
            latest = state;
            have_state = true;
            ++count;
        }
    }
}

// Stand-in for Webots: moves a point robot using the latest command.
void advance_fake_robot(RobotState& state, const AICommand& cmd, double dt_s) {
    state.heading += cmd.angular_velocity * dt_s;
    state.x += cmd.linear_velocity * std::cos(state.heading) * dt_s;
    state.y += cmd.linear_velocity * std::sin(state.heading) * dt_s;
    state.linear_velocity = cmd.linear_velocity;
    state.angular_velocity = cmd.angular_velocity;
    ++state.sequence;
}

unsigned long long u(std::uint64_t v) { return static_cast<unsigned long long>(v); }

}  // namespace

int main(int argc, char** argv) {
    const auto opt = parse_args(argc, argv);
    if (!opt) {
        print_usage();
        return 2;
    }
    std::signal(SIGINT, on_signal);
    std::signal(SIGTERM, on_signal);

    using Clock = std::chrono::steady_clock;
    edgepilot::ai::Workload workload(opt->profile, opt->burn_cpu, opt->seed);

    // Optional network output.
    const bool networked = !opt->target_ip.empty();
    net::UdpSocket socket;
    net::Endpoint target;
    if (networked) {
        if (!net::make_endpoint(opt->target_ip, opt->target_port, target) || !socket.open() ||
            !socket.set_nonblocking()) {
            std::fprintf(stderr, "network setup failed for %s:%u\n", opt->target_ip.c_str(), opt->target_port);
            return 1;
        }
    }

    // Optional robot-state input from the Webots bridge (localhost only).
    net::UdpSocket state_socket;
    const bool state_input = opt->state_port != 0;
    if (state_input) {
        if (!state_socket.open() || !state_socket.bind_to("127.0.0.1", opt->state_port) ||
            !state_socket.set_nonblocking()) {
            std::fprintf(stderr, "could not listen for robot state on 127.0.0.1:%u\n", opt->state_port);
            return 1;
        }
    }
    RobotState webots_state;
    bool have_webots_state = false;
    std::uint64_t states_received = 0;
    net::Endpoint dashboard;
    if (opt->dashboard_port != 0) net::make_endpoint("127.0.0.1", opt->dashboard_port, dashboard);

    std::printf("EdgePilot RT AI worker (protocol v%d)\n", edgepilot::kProtocolVersion);
    std::printf("profile=%s  mode=%s  duration=%s  seed=%u  target=%s\n",
                edgepilot::ai::profile_name(opt->profile), opt->burn_cpu ? "cpu" : "sleep",
                opt->duration_s > 0 ? (std::to_string(opt->duration_s) + "s").c_str() : "until Ctrl+C",
                opt->seed, networked ? target.to_string().c_str() : "none (local only)");
    std::fflush(stdout);

    RobotState state;
    AICommand last_command;
    last_command.mode = edgepilot::CommandMode::Stop;  // start stopped
    std::uint32_t sequence = 0;

    long long count = 0, total_us = 0;
    long long min_us = std::numeric_limits<long long>::max(), max_us = 0;
    double last_took_ms = 0.0;
    std::uint64_t sent = 0, send_failures = 0;
    ReplyStats replies;

    const auto start = Clock::now();
    auto previous = start;
    auto last_status = start;
    bool announced_unavailable = false;

    auto print_status = [&](Clock::time_point now) {
        if (!opt->quiet || now - last_status < 1s) return;
        last_status = now;
        std::printf("[%3llds] commands=%lld last_took=%6.1f ms sent=%llu state=%s(%llu) pos=(%5.2f,%5.2f)\n",
                    static_cast<long long>(std::chrono::duration_cast<std::chrono::seconds>(now - start).count()),
                    count, last_took_ms, u(sent), have_webots_state ? "webots" : "fake", u(states_received),
                    state.x, state.y);
        std::fflush(stdout);
    };

    while (!g_stop_requested) {
        const auto now = Clock::now();
        if (opt->duration_s > 0 && now - start >= std::chrono::seconds(opt->duration_s)) break;

        // 1. Read the latest robot state (fake robot for now) and any replies.
        if (state_input) drain_states(state_socket, webots_state, have_webots_state, states_received);
        if (have_webots_state) {
            state = webots_state;  // real robot pose from Webots
        } else {
            advance_fake_robot(state, last_command, std::chrono::duration<double>(now - previous).count());
        }
        previous = now;
        if (networked) drain_replies(socket, replies);

        // 2. "Unavailable" models a hung or broken AI: alive, but silent.
        if (opt->profile == Profile::Unavailable) {
            if (!announced_unavailable) {
                std::printf("AI unavailable: producing no commands\n");
                std::fflush(stdout);
                announced_unavailable = true;
            }
            print_status(now);
            std::this_thread::sleep_for(100ms);
            continue;
        }

        // 3. Simulated inference with unpredictable duration, then decide.
        const auto took = workload.run();
        last_command = edgepilot::ai::decide(state, ++sequence);

        // 4. Send to the QNX controller.
        if (networked) {
            std::uint8_t out[wire::kMaxMessageSize];
            const std::size_t n = wire::encode(last_command, out, sizeof out);
            if (socket.send_to(out, n, target)) {
                ++sent;
            } else {
                ++send_failures;
            }
            if (dashboard.valid) {  // AI timing for the dashboard (monitoring only)
                char text[64];
                const int len = std::snprintf(text, sizeof text, "AI took_ms=%.2f seq=%u",
                                              took.count() / 1000.0, last_command.sequence);
                socket.send_to(reinterpret_cast<const std::uint8_t*>(text), static_cast<std::size_t>(len), dashboard);
            }
        }

        const long long us = took.count();
        last_took_ms = us / 1000.0;
        ++count;
        total_us += us;
        min_us = std::min(min_us, us);
        max_us = std::max(max_us, us);

        if (opt->quiet) {
            print_status(Clock::now());
        } else {
            std::printf("seq=%6u  took=%7.2f ms  v=%5.3f m/s  w=%5.2f rad/s  conf=%.2f  pos=(%5.2f, %5.2f)",
                        last_command.sequence, last_took_ms, last_command.linear_velocity,
                        last_command.angular_velocity, last_command.confidence, state.x, state.y);
            if (networked) {
                std::printf("  | controller=%s",
                            replies.have_last ? controller_mode_name(replies.last.mode) : "-");
            }
            std::printf("\n");
            std::fflush(stdout);
        }
    }

    std::printf("\n--- summary ---\nprofile=%s  commands=%lld\n", edgepilot::ai::profile_name(opt->profile), count);
    if (count > 0) {
        std::printf("processing time: min=%.2f ms  avg=%.2f ms  max=%.2f ms\n",
                    min_us / 1000.0, (total_us / 1000.0) / count, max_us / 1000.0);
    }
    if (networked) {
        std::printf("network: sent=%llu send_failures=%llu replies=%llu invalid_replies=%llu last_controller_mode=%s\n",
                    u(sent), u(send_failures), u(replies.received), u(replies.invalid),
                    replies.have_last ? controller_mode_name(replies.last.mode) : "-");
    }
    return 0;
}
