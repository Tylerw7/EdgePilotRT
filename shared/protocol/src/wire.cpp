#include "edgepilot/wire.hpp"

#include <cmath>
#include <cstring>
#include <initializer_list>
#include <limits>

#include "edgepilot/protocol_version.hpp"

namespace edgepilot::wire {

// Fail the build (not the robot) if a platform uses non-standard floats.
static_assert(std::numeric_limits<double>::is_iec559, "IEEE-754 double required");
static_assert(std::numeric_limits<float>::is_iec559, "IEEE-754 float required");
static_assert(kRobotStateSize <= kMaxMessageSize, "kMaxMessageSize too small");
static_assert(kTelemetrySize <= kMaxMessageSize, "kMaxMessageSize too small");

namespace {

// Writes big-endian values one byte at a time. Building numbers from bytes
// like this works identically on every CPU, whatever its native byte order.
class Writer {
public:
    explicit Writer(std::uint8_t* out) : p_(out) {}
    void u8(std::uint8_t v) { *p_++ = v; }
    void u16(std::uint16_t v) {
        u8(static_cast<std::uint8_t>(v >> 8));
        u8(static_cast<std::uint8_t>(v));
    }
    void u32(std::uint32_t v) {
        u16(static_cast<std::uint16_t>(v >> 16));
        u16(static_cast<std::uint16_t>(v));
    }
    void u64(std::uint64_t v) {
        u32(static_cast<std::uint32_t>(v >> 32));
        u32(static_cast<std::uint32_t>(v));
    }
    void f32(float v) {
        std::uint32_t bits;
        std::memcpy(&bits, &v, sizeof bits);  // reinterpret the float's bits safely
        u32(bits);
    }
    void f64(double v) {
        std::uint64_t bits;
        std::memcpy(&bits, &v, sizeof bits);
        u64(bits);
    }

private:
    std::uint8_t* p_;
};

class Reader {
public:
    explicit Reader(const std::uint8_t* in) : p_(in) {}
    std::uint8_t u8() { return *p_++; }
    std::uint16_t u16() {
        const std::uint16_t hi = u8();
        const std::uint16_t lo = u8();
        return static_cast<std::uint16_t>((hi << 8) | lo);
    }
    std::uint32_t u32() {
        const std::uint32_t hi = u16();
        const std::uint32_t lo = u16();
        return (hi << 16) | lo;
    }
    std::uint64_t u64() {
        const std::uint64_t hi = u32();
        const std::uint64_t lo = u32();
        return (hi << 32) | lo;
    }
    float f32() {
        const std::uint32_t bits = u32();
        float v;
        std::memcpy(&v, &bits, sizeof v);
        return v;
    }
    double f64() {
        const std::uint64_t bits = u64();
        double v;
        std::memcpy(&v, &bits, sizeof v);
        return v;
    }

private:
    const std::uint8_t* p_;
};

void write_header(Writer& w, MessageType type, std::uint32_t sequence) {
    w.u16(kMagic);
    w.u8(static_cast<std::uint8_t>(kProtocolVersion));
    w.u8(static_cast<std::uint8_t>(type));
    w.u32(sequence);
}

// Validates the header for an expected type and size; reads the sequence.
DecodeResult read_header(Reader& r, std::size_t length, MessageType expected_type,
                         std::size_t expected_size, std::uint32_t& sequence) {
    if (length < kHeaderSize) return DecodeResult::TooShort;
    if (r.u16() != kMagic) return DecodeResult::BadMagic;
    if (r.u8() != kProtocolVersion) return DecodeResult::BadVersion;
    if (r.u8() != static_cast<std::uint8_t>(expected_type)) return DecodeResult::WrongType;
    if (length != expected_size) return DecodeResult::WrongSize;
    sequence = r.u32();
    return DecodeResult::Ok;
}

bool all_finite(std::initializer_list<double> values) {
    for (double v : values) {
        if (!std::isfinite(v)) return false;
    }
    return true;
}

}  // namespace

const char* to_string(DecodeResult result) {
    switch (result) {
        case DecodeResult::Ok:         return "ok";
        case DecodeResult::TooShort:   return "too short";
        case DecodeResult::BadMagic:   return "bad magic";
        case DecodeResult::BadVersion: return "bad version";
        case DecodeResult::WrongType:  return "wrong type";
        case DecodeResult::WrongSize:  return "wrong size";
        case DecodeResult::BadValue:   return "bad value";
    }
    return "unknown";
}

// ---------------- AICommand ----------------

std::size_t encode(const AICommand& msg, std::uint8_t* out, std::size_t capacity) {
    if (capacity < kAICommandSize) return 0;
    Writer w(out);
    write_header(w, MessageType::AICommand, msg.sequence);
    w.f64(msg.linear_velocity);
    w.f64(msg.angular_velocity);
    w.u8(static_cast<std::uint8_t>(msg.mode));
    w.f32(msg.confidence);
    return kAICommandSize;
}

DecodeResult decode(const std::uint8_t* data, std::size_t length, AICommand& out) {
    Reader r(data);
    std::uint32_t sequence = 0;
    const DecodeResult header = read_header(r, length, MessageType::AICommand, kAICommandSize, sequence);
    if (header != DecodeResult::Ok) return header;

    AICommand msg;
    msg.sequence = sequence;
    msg.linear_velocity = r.f64();
    msg.angular_velocity = r.f64();
    const std::uint8_t mode = r.u8();
    msg.confidence = r.f32();

    if (mode > static_cast<std::uint8_t>(CommandMode::Stop)) return DecodeResult::BadValue;
    msg.mode = static_cast<CommandMode>(mode);
    if (!all_finite({msg.linear_velocity, msg.angular_velocity, msg.confidence})) return DecodeResult::BadValue;
    if (msg.confidence < 0.0f || msg.confidence > 1.0f) return DecodeResult::BadValue;

    out = msg;
    return DecodeResult::Ok;
}

// ---------------- RobotState ----------------

std::size_t encode(const RobotState& msg, std::uint8_t* out, std::size_t capacity) {
    if (capacity < kRobotStateSize) return 0;
    Writer w(out);
    write_header(w, MessageType::RobotState, msg.sequence);
    w.f64(msg.x);
    w.f64(msg.y);
    w.f64(msg.heading);
    w.f64(msg.linear_velocity);
    w.f64(msg.angular_velocity);
    return kRobotStateSize;
}

DecodeResult decode(const std::uint8_t* data, std::size_t length, RobotState& out) {
    Reader r(data);
    std::uint32_t sequence = 0;
    const DecodeResult header = read_header(r, length, MessageType::RobotState, kRobotStateSize, sequence);
    if (header != DecodeResult::Ok) return header;

    RobotState msg;
    msg.sequence = sequence;
    msg.x = r.f64();
    msg.y = r.f64();
    msg.heading = r.f64();
    msg.linear_velocity = r.f64();
    msg.angular_velocity = r.f64();
    if (!all_finite({msg.x, msg.y, msg.heading, msg.linear_velocity, msg.angular_velocity})) {
        return DecodeResult::BadValue;
    }

    out = msg;
    return DecodeResult::Ok;
}

// ---------------- MotorCommand ----------------

std::size_t encode(const MotorCommand& msg, std::uint8_t* out, std::size_t capacity) {
    if (capacity < kMotorCommandSize) return 0;
    Writer w(out);
    write_header(w, MessageType::MotorCommand, msg.sequence);
    w.f64(msg.left_wheel_velocity);
    w.f64(msg.right_wheel_velocity);
    w.u8(static_cast<std::uint8_t>(msg.mode));
    return kMotorCommandSize;
}

DecodeResult decode(const std::uint8_t* data, std::size_t length, MotorCommand& out) {
    Reader r(data);
    std::uint32_t sequence = 0;
    const DecodeResult header = read_header(r, length, MessageType::MotorCommand, kMotorCommandSize, sequence);
    if (header != DecodeResult::Ok) return header;

    MotorCommand msg;
    msg.sequence = sequence;
    msg.left_wheel_velocity = r.f64();
    msg.right_wheel_velocity = r.f64();
    const std::uint8_t mode = r.u8();

    if (mode > static_cast<std::uint8_t>(ControllerMode::Recovery)) return DecodeResult::BadValue;
    msg.mode = static_cast<ControllerMode>(mode);
    if (!all_finite({msg.left_wheel_velocity, msg.right_wheel_velocity})) return DecodeResult::BadValue;

    out = msg;
    return DecodeResult::Ok;
}

// ---------------- TelemetryReport ----------------

std::size_t encode(const TelemetryReport& msg, std::uint8_t* out, std::size_t capacity) {
    if (capacity < kTelemetrySize) return 0;
    Writer w(out);
    write_header(w, MessageType::Telemetry, msg.sequence);
    w.u8(static_cast<std::uint8_t>(msg.mode));
    w.f64(msg.command_age_ms);
    w.f64(msg.loop_period_ms);
    w.f64(msg.jitter_max_us);
    w.f64(msg.exec_max_us);
    w.f64(msg.wake_latency_max_us);
    w.u32(msg.deadline_misses);
    w.u32(msg.commands_accepted);
    return kTelemetrySize;
}

DecodeResult decode(const std::uint8_t* data, std::size_t length, TelemetryReport& out) {
    Reader r(data);
    std::uint32_t sequence = 0;
    const DecodeResult header = read_header(r, length, MessageType::Telemetry, kTelemetrySize, sequence);
    if (header != DecodeResult::Ok) return header;

    TelemetryReport msg;
    msg.sequence = sequence;
    const std::uint8_t mode = r.u8();
    msg.command_age_ms = r.f64();
    msg.loop_period_ms = r.f64();
    msg.jitter_max_us = r.f64();
    msg.exec_max_us = r.f64();
    msg.wake_latency_max_us = r.f64();
    msg.deadline_misses = r.u32();
    msg.commands_accepted = r.u32();

    if (mode > static_cast<std::uint8_t>(ControllerMode::Recovery)) return DecodeResult::BadValue;
    msg.mode = static_cast<ControllerMode>(mode);
    if (!all_finite({msg.command_age_ms, msg.loop_period_ms, msg.jitter_max_us, msg.exec_max_us,
                     msg.wake_latency_max_us})) {
        return DecodeResult::BadValue;
    }
    out = msg;
    return DecodeResult::Ok;
}

// ---------------- Header peek ----------------

DecodeResult peek_type(const std::uint8_t* data, std::size_t length, MessageType& type) {
    if (length < kHeaderSize) return DecodeResult::TooShort;
    Reader r(data);
    if (r.u16() != kMagic) return DecodeResult::BadMagic;
    if (r.u8() != kProtocolVersion) return DecodeResult::BadVersion;
    const std::uint8_t raw = r.u8();
    if (raw < static_cast<std::uint8_t>(MessageType::AICommand) ||
        raw > static_cast<std::uint8_t>(MessageType::Telemetry)) {
        return DecodeResult::WrongType;
    }
    type = static_cast<MessageType>(raw);
    return DecodeResult::Ok;
}

}  // namespace edgepilot::wire
