// Unit tests for the wire format. Built and run on BOTH the host and QNX.

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <limits>

#include "check.hpp"
#include "edgepilot/wire.hpp"

using namespace edgepilot;
using namespace edgepilot::wire;

int main() {
    std::uint8_t buf[kMaxMessageSize];

    // --- AICommand round trip ---
    AICommand cmd;
    cmd.sequence = 0x01020304;
    cmd.linear_velocity = 0.06;
    cmd.angular_velocity = -1.25;
    cmd.mode = CommandMode::Drive;
    cmd.confidence = 0.75f;

    CHECK(encode(cmd, buf, sizeof buf) == kAICommandSize);

    // Exact byte layout of the header: "EP", version 1, type 1, big-endian sequence.
    CHECK(buf[0] == 0x45 && buf[1] == 0x50);
    CHECK(buf[2] == 1);
    CHECK(buf[3] == 1);
    CHECK(buf[4] == 0x01 && buf[5] == 0x02 && buf[6] == 0x03 && buf[7] == 0x04);

    MessageType type{};
    CHECK(peek_type(buf, kAICommandSize, type) == DecodeResult::Ok);
    CHECK(type == MessageType::AICommand);

    AICommand back;
    CHECK(decode(buf, kAICommandSize, back) == DecodeResult::Ok);
    CHECK(back.sequence == cmd.sequence);
    CHECK(back.linear_velocity == cmd.linear_velocity);    // bit-exact
    CHECK(back.angular_velocity == cmd.angular_velocity);
    CHECK(back.mode == cmd.mode);
    CHECK(back.confidence == cmd.confidence);

    // --- Rejections ---
    AICommand untouched;
    untouched.sequence = 999;
    CHECK(decode(buf, 4, untouched) == DecodeResult::TooShort);
    CHECK(decode(buf, kAICommandSize - 1, untouched) == DecodeResult::WrongSize);
    CHECK(untouched.sequence == 999);  // output not modified on failure

    std::uint8_t bad[kMaxMessageSize];
    for (std::size_t i = 0; i < kAICommandSize; ++i) bad[i] = buf[i];
    bad[0] = 0x00;
    CHECK(decode(bad, kAICommandSize, untouched) == DecodeResult::BadMagic);

    for (std::size_t i = 0; i < kAICommandSize; ++i) bad[i] = buf[i];
    bad[2] = 99;
    CHECK(decode(bad, kAICommandSize, untouched) == DecodeResult::BadVersion);

    RobotState wrong;
    CHECK(decode(buf, kAICommandSize, wrong) == DecodeResult::WrongType);

    AICommand nan_cmd = cmd;
    nan_cmd.linear_velocity = std::numeric_limits<double>::quiet_NaN();
    encode(nan_cmd, bad, sizeof bad);
    CHECK(decode(bad, kAICommandSize, untouched) == DecodeResult::BadValue);

    for (std::size_t i = 0; i < kAICommandSize; ++i) bad[i] = buf[i];
    bad[kHeaderSize + 16] = 42;  // invalid CommandMode byte
    CHECK(decode(bad, kAICommandSize, untouched) == DecodeResult::BadValue);

    CHECK(encode(cmd, buf, kAICommandSize - 1) == 0);  // buffer too small

    // --- RobotState round trip ---
    RobotState st;
    st.sequence = 7;
    st.x = 1.5; st.y = -0.25; st.heading = 3.14159;
    st.linear_velocity = 0.05; st.angular_velocity = 0.5;
    CHECK(encode(st, buf, sizeof buf) == kRobotStateSize);
    RobotState st_back;
    CHECK(decode(buf, kRobotStateSize, st_back) == DecodeResult::Ok);
    CHECK(st_back.x == st.x && st_back.y == st.y && st_back.heading == st.heading);

    // --- MotorCommand round trip ---
    MotorCommand mc;
    mc.sequence = 42;
    mc.left_wheel_velocity = 3.0;
    mc.right_wheel_velocity = -3.0;
    mc.mode = ControllerMode::Fallback;
    CHECK(encode(mc, buf, sizeof buf) == kMotorCommandSize);
    MotorCommand mc_back;
    CHECK(decode(buf, kMotorCommandSize, mc_back) == DecodeResult::Ok);
    CHECK(mc_back.mode == ControllerMode::Fallback);
    CHECK(mc_back.right_wheel_velocity == -3.0);

    // --- TelemetryReport round trip ---
    TelemetryReport tr;
    tr.sequence = 9;
    tr.mode = ControllerMode::Degraded;
    tr.command_age_ms = 160.5;
    tr.loop_period_ms = 10.0;
    tr.jitter_max_us = 85.0;
    tr.exec_max_us = 2.5;
    tr.wake_latency_max_us = 610.0;
    tr.commands_accepted = 1234;
    CHECK(encode(tr, buf, sizeof buf) == kTelemetrySize);
    CHECK(peek_type(buf, kTelemetrySize, type) == DecodeResult::Ok && type == MessageType::Telemetry);
    TelemetryReport tr_back;
    CHECK(decode(buf, kTelemetrySize, tr_back) == DecodeResult::Ok);
    CHECK(tr_back.mode == ControllerMode::Degraded && tr_back.command_age_ms == 160.5);
    CHECK(tr_back.commands_accepted == 1234);

    std::puts("wire tests passed");
    return 0;
}
