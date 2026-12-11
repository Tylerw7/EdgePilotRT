// Runs on QNX only (the control library is QNX-specific).
#include <cmath>
#include <cstdio>

#include "check.hpp"
#include "control_loop.hpp"

using namespace edgepilot;

bool near(double a, double b) { return std::fabs(a - b) < 1e-9; }

int main() {
    AICommand straight;
    straight.linear_velocity = 0.0615;  // 0.0615 / 0.0205 = 3.0 rad/s per wheel
    MotorCommand m = compute_motor_command(straight, 1, ControllerMode::Normal, 1.0);
    CHECK(near(m.left_wheel_velocity, 3.0) && near(m.right_wheel_velocity, 3.0));
    CHECK(m.sequence == 1 && m.mode == ControllerMode::Normal);

    m = compute_motor_command(straight, 2, ControllerMode::Degraded, 0.5);  // half speed
    CHECK(near(m.left_wheel_velocity, 1.5) && near(m.right_wheel_velocity, 1.5));

    AICommand turn;
    turn.linear_velocity = 0.06;
    turn.angular_velocity = 0.5;  // turning left: right wheel faster
    m = compute_motor_command(turn, 3, ControllerMode::Normal, 1.0);
    CHECK(m.right_wheel_velocity > m.left_wheel_velocity);

    AICommand fast;
    fast.linear_velocity = 10.0;  // far too fast: clamp to the motor limit
    m = compute_motor_command(fast, 4, ControllerMode::Normal, 1.0);
    CHECK(near(m.left_wheel_velocity, 6.28) && near(m.right_wheel_velocity, 6.28));

    m = compute_motor_command(turn, 5, ControllerMode::Fallback, 0.0);  // stopped
    CHECK(m.left_wheel_velocity == 0.0 && m.right_wheel_velocity == 0.0);

    AICommand stop_cmd = turn;
    stop_cmd.mode = CommandMode::Stop;  // AI explicitly says stop
    m = compute_motor_command(stop_cmd, 6, ControllerMode::Normal, 1.0);
    CHECK(m.left_wheel_velocity == 0.0 && m.right_wheel_velocity == 0.0);

    std::puts("motor math tests passed");
    return 0;
}
