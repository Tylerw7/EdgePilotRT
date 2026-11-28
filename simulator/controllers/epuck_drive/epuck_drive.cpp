// EdgePilot RT - Phase 2 Webots controller.
// Drives the e-puck in a repeating forward/turn pattern and prints its
// estimated position (odometry) and velocity once per second.

#include <webots/Motor.hpp>
#include <webots/PositionSensor.hpp>
#include <webots/Robot.hpp>

#include <cmath>
#include <cstdio>

namespace {

// e-puck physical constants (from the Webots e-puck documentation).
constexpr double kMaxWheelSpeed = 6.28;   // rad/s
constexpr double kWheelRadius   = 0.0205; // m
constexpr double kAxleLength    = 0.052;  // m, distance between the wheels

// Simple behavior pattern, in seconds.
constexpr double kForwardTime = 4.0;
constexpr double kTurnTime    = 1.0;

struct Pose {
    double x = 0.0;      // m
    double y = 0.0;      // m
    double theta = 0.0;  // rad, heading
};

}  // namespace

int main() {
    webots::Robot robot;
    const int timeStepMs = static_cast<int>(robot.getBasicTimeStep());
    const double dt = timeStepMs / 1000.0;

    // Motors: setting position to infinity switches them to velocity control.
    webots::Motor* leftMotor = robot.getMotor("left wheel motor");
    webots::Motor* rightMotor = robot.getMotor("right wheel motor");
    leftMotor->setPosition(INFINITY);
    rightMotor->setPosition(INFINITY);
    leftMotor->setVelocity(0.0);
    rightMotor->setVelocity(0.0);

    // Wheel encoders: report total wheel rotation in radians.
    webots::PositionSensor* leftEncoder = robot.getPositionSensor("left wheel sensor");
    webots::PositionSensor* rightEncoder = robot.getPositionSensor("right wheel sensor");
    leftEncoder->enable(timeStepMs);
    rightEncoder->enable(timeStepMs);

    // Sensors return valid values only after the first step.
    robot.step(timeStepMs);
    double prevLeft = leftEncoder->getValue();
    double prevRight = rightEncoder->getValue();

    Pose pose;
    double elapsed = 0.0;
    double lastPrint = 0.0;

    while (robot.step(timeStepMs) != -1) {
        elapsed += dt;

        // --- 1. Decide what to do (later this comes from the AI via QNX) ---
        const double cycle = std::fmod(elapsed, kForwardTime + kTurnTime);
        double leftSpeed = 0.0;
        double rightSpeed = 0.0;
        if (cycle < kForwardTime) {
            leftSpeed = rightSpeed = 0.5 * kMaxWheelSpeed;  // straight
        } else {
            leftSpeed = -0.3 * kMaxWheelSpeed;              // spin left in place
            rightSpeed = 0.3 * kMaxWheelSpeed;
        }
        leftMotor->setVelocity(leftSpeed);
        rightMotor->setVelocity(rightSpeed);

        // --- 2. Read sensors and update odometry ---
        const double left = leftEncoder->getValue();
        const double right = rightEncoder->getValue();
        const double dLeft = (left - prevLeft) * kWheelRadius;    // m moved by left wheel
        const double dRight = (right - prevRight) * kWheelRadius; // m moved by right wheel
        prevLeft = left;
        prevRight = right;

        const double distance = (dLeft + dRight) / 2.0;
        const double dTheta = (dRight - dLeft) / kAxleLength;
        pose.x += distance * std::cos(pose.theta + dTheta / 2.0);
        pose.y += distance * std::sin(pose.theta + dTheta / 2.0);
        pose.theta += dTheta;

        const double linearVel = distance / dt;   // m/s
        const double angularVel = dTheta / dt;    // rad/s

        // --- 3. Report state once per second ---
        if (elapsed - lastPrint >= 1.0) {
            lastPrint = elapsed;
            std::printf("t=%5.1fs  x=%6.3f m  y=%6.3f m  heading=%6.1f deg  v=%5.3f m/s  w=%5.2f rad/s\n",
                        elapsed, pose.x, pose.y, pose.theta * 180.0 / M_PI, linearVel, angularVel);
            std::fflush(stdout);
        }
    }
    return 0;
}
