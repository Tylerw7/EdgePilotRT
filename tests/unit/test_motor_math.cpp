// Runs on QNX only (the control library is QNX-specific).
#include <cmath>
#include <cstdio>

#include "check.hpp"
#include "control_loop.hpp"

using namespace edgepilot;

bool near(double a, double b) { return std::fabs(a - b) < 1e-9; }

int main() {
    AICommand straight;
    straight.linear_velocity = 0.0615;  // m/s -> 0.0615 / 0.0205 = 3.0 rad/s per wheel
    MotorCommand m = compute_motor_command(straight, 1, ControllerMode::Normal);
    CHECK(near(m.left_wheel_velocity, 3.0) && near(m.right_wheel_velocity, 3.0));
    CHECK(m.sequence == 1 && m.mode == ControllerMode::Normal);

    AICommand turn;
    turn.linear_velocity = 0.06;
    turn.angular_velocity = 0.5;  // turning left: right wheel faster
    m = compute_motor_command(turn, 2, ControllerMode::Normal);
    CHECK(m.right_wheel_velocity > m.left_wheel_velocity);

    AICommand fast;
    fast.linear_velocity = 10.0;  // way too fast: must clamp to the motor limit
    m = compute_motor_command(fast, 3, ControllerMode::Normal);
    CHECK(near(m.left_wheel_velocity, 6.28) && near(m.right_wheel_velocity, 6.28));

    m = compute_motor_command(turn, 4, ControllerMode::Fallback);  // fallback: stop
    CHECK(m.left_wheel_velocity == 0.0 && m.right_wheel_velocity == 0.0);

    AICommand stop_cmd = turn;
    stop_cmd.mode = CommandMode::Stop;  // AI explicitly says stop
    m = compute_motor_command(stop_cmd, 5, ControllerMode::Normal);
    CHECK(m.left_wheel_velocity == 0.0 && m.right_wheel_velocity == 0.0);

    std::puts("motor math tests passed");
    return 0;
}
