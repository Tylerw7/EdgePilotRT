#pragma once

// EdgePilot RT wire format. See docs/communication-protocol.md.
//
// Rules:
//  - All multi-byte integers are big-endian (network byte order).
//  - double = IEEE-754 binary64, float = IEEE-754 binary32, sent big-endian.
//  - Every message starts with an 8-byte header:
//      magic (u16) | version (u8) | type (u8) | sequence (u32)
//  - Messages have a fixed size per type; anything else is rejected.
//  - No heap allocation anywhere (safe for the real-time path).

#include <cstddef>
#include <cstdint>

#include "edgepilot/messages.hpp"

namespace edgepilot::wire {

constexpr std::uint16_t kMagic = 0x4550;  // ASCII "EP"
constexpr std::size_t kHeaderSize = 8;
constexpr std::size_t kAICommandSize = kHeaderSize + 8 + 8 + 1 + 4;  // 29
constexpr std::size_t kRobotStateSize = kHeaderSize + 5 * 8;         // 48
constexpr std::size_t kMotorCommandSize = kHeaderSize + 8 + 8 + 1;   // 25
constexpr std::size_t kTelemetrySize = kHeaderSize + 1 + 5 * 8 + 4 + 4;  // 57
constexpr std::size_t kMaxMessageSize = 64;  // receive buffers use this size

enum class MessageType : std::uint8_t {
    AICommand = 1,
    RobotState = 2,
    MotorCommand = 3,
    Telemetry = 4,
};

enum class DecodeResult : std::uint8_t {
    Ok,
    TooShort,    // fewer bytes than a header
    BadMagic,    // not an EdgePilot message
    BadVersion,  // incompatible protocol version
    WrongType,   // unknown type, or not the type the caller asked for
    WrongSize,   // length does not match the message type
    BadValue,    // NaN/infinite number or out-of-range enum
};

const char* to_string(DecodeResult result);

// Encoders write into `out` and return the number of bytes written,
// or 0 if `capacity` is too small.
std::size_t encode(const AICommand& msg, std::uint8_t* out, std::size_t capacity);
std::size_t encode(const RobotState& msg, std::uint8_t* out, std::size_t capacity);
std::size_t encode(const MotorCommand& msg, std::uint8_t* out, std::size_t capacity);
std::size_t encode(const TelemetryReport& msg, std::uint8_t* out, std::size_t capacity);

// Reads only the header, so a receiver can choose which decoder to call.
DecodeResult peek_type(const std::uint8_t* data, std::size_t length, MessageType& type);

// Decoders only write to `out` when they return DecodeResult::Ok.
DecodeResult decode(const std::uint8_t* data, std::size_t length, AICommand& out);
DecodeResult decode(const std::uint8_t* data, std::size_t length, RobotState& out);
DecodeResult decode(const std::uint8_t* data, std::size_t length, MotorCommand& out);
DecodeResult decode(const std::uint8_t* data, std::size_t length, TelemetryReport& out);

}  // namespace edgepilot::wire
