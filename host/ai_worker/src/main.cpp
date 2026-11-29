// EdgePilot RT - AI worker (Phase 3).
// Repeatedly: read robot state -> simulate slow AI work -> produce a command.
// For now the robot state comes from a tiny built-in stand-in robot;
// Phase 4 replaces it with real data from Webots.

#include <algorithm>
#include <chrono>
#include <cmath>
#include <csignal>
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

using namespace std::chrono_literals;
using edgepilot::AICommand;
using edgepilot::RobotState;
using edgepilot::ai::Profile;

namespace {

// Set by Ctrl+C (SIGINT) or kill (SIGTERM). sig_atomic_t is the only type
// that is safe to write from a signal handler.
volatile std::sig_atomic_t g_stop_requested = 0;
void on_signal(int) { g_stop_requested = 1; }

struct Options {
    Profile profile = Profile::Normal;
    bool burn_cpu = false;
    int duration_s = 0;    // 0 = run until Ctrl+C
    unsigned seed = 42;    // fixed seed = repeatable runs
};

void print_usage() {
    std::fprintf(stderr,
        "Usage: edgepilot_ai_worker [--profile fast|normal|slow|overloaded|unavailable]\n"
        "                           [--cpu] [--duration SECONDS] [--seed N]\n"
        "  --cpu       burn CPU during processing instead of sleeping\n");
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
        } else {
            return std::nullopt;
        }
    }
    return opt;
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

    std::printf("EdgePilot RT AI worker (protocol v%d)\n", edgepilot::kProtocolVersion);
    std::printf("profile=%s  mode=%s  duration=%s  seed=%u\n",
                edgepilot::ai::profile_name(opt->profile),
                opt->burn_cpu ? "cpu" : "sleep",
                opt->duration_s > 0 ? std::to_string(opt->duration_s).append("s").c_str() : "until Ctrl+C",
                opt->seed);
    std::fflush(stdout);

    RobotState state;
    AICommand last_command;
    last_command.mode = edgepilot::CommandMode::Stop;  // start stopped
    std::uint32_t sequence = 0;

    // Statistics about processing time, in microseconds.
    long long count = 0, total_us = 0;
    long long min_us = std::numeric_limits<long long>::max(), max_us = 0;

    const auto start = Clock::now();
    auto previous = start;
    bool announced_unavailable = false;

    while (!g_stop_requested) {
        const auto now = Clock::now();
        if (opt->duration_s > 0 && now - start >= std::chrono::seconds(opt->duration_s)) break;

        // 1. Read the latest robot state (fake robot for now).
        advance_fake_robot(state, last_command, std::chrono::duration<double>(now - previous).count());
        previous = now;

        // 2. "Unavailable" models a hung or broken AI: alive, but silent.
        if (opt->profile == Profile::Unavailable) {
            if (!announced_unavailable) {
                std::printf("AI unavailable: producing no commands\n");
                std::fflush(stdout);
                announced_unavailable = true;
            }
            std::this_thread::sleep_for(100ms);
            continue;
        }

        // 3. Simulated inference with unpredictable duration, then decide.
        const auto took = workload.run();
        last_command = edgepilot::ai::decide(state, ++sequence);

        const long long us = took.count();
        ++count;
        total_us += us;
        min_us = std::min(min_us, us);
        max_us = std::max(max_us, us);

        // 4. Output (Phase 4: send to the QNX controller instead of printing).
        std::printf("seq=%6u  took=%7.2f ms  v=%5.3f m/s  w=%5.2f rad/s  conf=%.2f  pos=(%5.2f, %5.2f)\n",
                    last_command.sequence, us / 1000.0,
                    last_command.linear_velocity, last_command.angular_velocity,
                    last_command.confidence, state.x, state.y);
        std::fflush(stdout);
    }

    std::printf("\n--- summary ---\nprofile=%s  commands=%lld\n",
                edgepilot::ai::profile_name(opt->profile), count);
    if (count > 0) {
        std::printf("processing time: min=%.2f ms  avg=%.2f ms  max=%.2f ms\n",
                    min_us / 1000.0, (total_us / 1000.0) / count, max_us / 1000.0);
    }
    return 0;
}
