// EdgePilot RT - Webots bridge (Phase 7).
//
// Runs as a Webots "extern" controller for the e-puck. Every simulation step:
//   wheel encoders -> odometry -> RobotState -> UDP to the QNX controller
//                                             -> UDP to the local AI worker
//   MotorCommand replies from QNX -> wheel speeds
//
// The QNX controller decides; this bridge only applies its decisions.
// Last-resort safety net: if NO MotorCommand arrives for --link-timeout-ms
// (default 500 ms, longer than QNX's 250 ms fallback), the bridge stops the
// wheels itself. That covers network loss, which QNX cannot reach across.

#include <webots/Motor.hpp>
#include <webots/PositionSensor.hpp>
#include <webots/Robot.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <string_view>

#include "edgepilot/messages.hpp"
#include "edgepilot/udp_socket.hpp"
#include "edgepilot/wire.hpp"

namespace net = edgepilot::net;
namespace wire = edgepilot::wire;
using edgepilot::ControllerMode;
using edgepilot::MotorCommand;
using edgepilot::RobotState;

namespace {

constexpr double kMaxWheelSpeed = 6.28;   // rad/s
constexpr double kWheelRadius = 0.0205;   // m
constexpr double kAxleLength = 0.052;     // m

struct Options {
    std::string qnx_ip;
    std::uint16_t qnx_port = 5600;
    std::uint16_t ai_port = 5601;
    int link_timeout_ms = 500;
    std::uint16_t dashboard_port = 5602;  // 0 = off
};

bool parse_args(int argc, char** argv, Options& opt) {
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg = argv[i];
        if (arg == "--qnx" && i + 1 < argc) {
            const std::string_view value = argv[++i];
            const auto colon = value.find(':');
            opt.qnx_ip = std::string(value.substr(0, colon));
            if (colon != std::string_view::npos) {
                opt.qnx_port = static_cast<std::uint16_t>(std::atoi(std::string(value.substr(colon + 1)).c_str()));
            }
        } else if (arg == "--ai-port" && i + 1 < argc) {
            opt.ai_port = static_cast<std::uint16_t>(std::atoi(argv[++i]));
        } else if (arg == "--dashboard-port" && i + 1 < argc) {
            opt.dashboard_port = static_cast<std::uint16_t>(std::atoi(argv[++i]));
        } else if (arg == "--link-timeout-ms" && i + 1 < argc) {
            opt.link_timeout_ms = std::atoi(argv[++i]);
        } else {
            return false;
        }
    }
    return !opt.qnx_ip.empty();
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

}  // namespace

int main(int argc, char** argv) {
    Options opt;
    if (!parse_args(argc, argv, opt)) {
        std::fprintf(stderr, "Usage: edgepilot_webots_bridge --qnx VM_IP[:PORT] [--ai-port N] [--dashboard-port N] [--link-timeout-ms MS]\n");
        return 2;
    }

    net::Endpoint qnx, ai, dashboard;
    net::UdpSocket socket;
    if (!net::make_endpoint(opt.qnx_ip, opt.qnx_port, qnx) || !net::make_endpoint("127.0.0.1", opt.ai_port, ai) ||
        !socket.open() || !socket.set_nonblocking()) {
        std::fprintf(stderr, "network setup failed\n");
        return 1;
    }
    if (opt.dashboard_port != 0) net::make_endpoint("127.0.0.1", opt.dashboard_port, dashboard);

    webots::Robot robot;
    const int time_step_ms = static_cast<int>(robot.getBasicTimeStep());
    const double dt = time_step_ms / 1000.0;

    webots::Motor* left_motor = robot.getMotor("left wheel motor");
    webots::Motor* right_motor = robot.getMotor("right wheel motor");
    left_motor->setPosition(INFINITY);
    right_motor->setPosition(INFINITY);
    left_motor->setVelocity(0.0);
    right_motor->setVelocity(0.0);
    webots::PositionSensor* left_encoder = robot.getPositionSensor("left wheel sensor");
    webots::PositionSensor* right_encoder = robot.getPositionSensor("right wheel sensor");
    left_encoder->enable(time_step_ms);
    right_encoder->enable(time_step_ms);

    std::printf("EdgePilot RT Webots bridge: QNX=%s  AI=%s  step=%d ms  link timeout=%d ms\n",
                qnx.to_string().c_str(), ai.to_string().c_str(), time_step_ms, opt.link_timeout_ms);
    std::fflush(stdout);

    robot.step(time_step_ms);  // sensors are valid after the first step
    double prev_left = left_encoder->getValue();
    double prev_right = right_encoder->getValue();

    using Clock = std::chrono::steady_clock;
    RobotState state;
    MotorCommand motor;
    bool have_motor = false;
    auto last_motor = Clock::now();
    std::uint64_t states_sent = 0, motors_received = 0;
    double elapsed = 0.0, last_print = 0.0;
    std::uint8_t out[wire::kMaxMessageSize];
    std::uint8_t in[wire::kMaxMessageSize];

    while (robot.step(time_step_ms) != -1) {
        elapsed += dt;

        // 1. Odometry from the wheel encoders.
        const double l = left_encoder->getValue();
        const double r = right_encoder->getValue();
        const double d_left = (l - prev_left) * kWheelRadius;
        const double d_right = (r - prev_right) * kWheelRadius;
        prev_left = l;
        prev_right = r;
        const double distance = (d_left + d_right) / 2.0;
        const double d_theta = (d_right - d_left) / kAxleLength;
        state.x += distance * std::cos(state.heading + d_theta / 2.0);
        state.y += distance * std::sin(state.heading + d_theta / 2.0);
        state.heading += d_theta;
        state.linear_velocity = distance / dt;
        state.angular_velocity = d_theta / dt;
        ++state.sequence;

        // 2. Publish the state to QNX and to the AI worker.
        const std::size_t n = wire::encode(state, out, sizeof out);
        socket.send_to(out, n, qnx);
        socket.send_to(out, n, ai);
        if (dashboard.valid) socket.send_to(out, n, dashboard);
        ++states_sent;

        // 3. Read every MotorCommand QNX has sent; keep the newest.
        for (;;) {
            net::Endpoint from;
            const long got = socket.receive(in, sizeof in, from);
            if (got <= 0) break;
            // Forward everything QNX sends (motor commands + telemetry) to the dashboard.
            if (dashboard.valid) socket.send_to(in, static_cast<std::size_t>(got), dashboard);
            MotorCommand m;
            if (wire::decode(in, static_cast<std::size_t>(got), m) == wire::DecodeResult::Ok) {
                motor = m;
                have_motor = true;
                last_motor = Clock::now();
                ++motors_received;
            }
        }

        // 4. Apply QNX's decision (or stop if the link to QNX is lost).
        const auto age_ms =
            std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - last_motor).count();
        const bool link_ok = have_motor && age_ms <= opt.link_timeout_ms;
        const double left_speed = link_ok ? std::clamp(motor.left_wheel_velocity, -kMaxWheelSpeed, kMaxWheelSpeed) : 0.0;
        const double right_speed = link_ok ? std::clamp(motor.right_wheel_velocity, -kMaxWheelSpeed, kMaxWheelSpeed) : 0.0;
        left_motor->setVelocity(left_speed);
        right_motor->setVelocity(right_speed);

        // 5. Status once per second.
        if (elapsed - last_print >= 1.0) {
            last_print = elapsed;
            std::printf("t=%6.1fs  QNX mode=%-8s wheels L=%5.2f R=%5.2f  pos=(%5.2f, %5.2f) heading=%6.1f deg  "
                        "states sent=%llu motor msgs=%llu%s\n",
                        elapsed, have_motor ? mode_name(motor.mode) : "-", left_speed, right_speed, state.x, state.y,
                        state.heading * 180.0 / M_PI, static_cast<unsigned long long>(states_sent),
                        static_cast<unsigned long long>(motors_received),
                        link_ok ? "" : (have_motor ? "  [LINK LOST: stopped locally]" : "  [waiting for QNX]"));
            std::fflush(stdout);
        }
    }
    return 0;
}
