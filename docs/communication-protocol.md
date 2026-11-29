# Communication Protocol

Defined in `shared/protocol/include/edgepilot/wire.hpp`, implemented in
`shared/protocol/src/wire.cpp`, tested in `tests/unit/test_wire.cpp`
(on both the host and the QNX target).

## Encoding rules
- Multi-byte integers: big-endian (network byte order).
- `f64` = IEEE-754 binary64, `f32` = IEEE-754 binary32, both big-endian.
- Fixed size per message type; any other length is rejected.
- No raw C++ structs on the wire.

## Header (8 bytes, every message)

| Offset | Field | Type | Value |
|---|---|---|---|
| 0 | magic | u16 | 0x4550 ("EP") |
| 2 | version | u8 | 1 |
| 3 | type | u8 | 1 = AICommand, 2 = RobotState, 3 = MotorCommand |
| 4 | sequence | u32 | sender-assigned, increasing |

## AICommand (type 1, 29 bytes): AI worker → QNX controller

| Offset | Field | Type | Unit |
|---|---|---|---|
| 8 | linear_velocity | f64 | m/s |
| 16 | angular_velocity | f64 | rad/s |
| 24 | mode | u8 | 0 = Drive, 1 = Stop |
| 25 | confidence | f32 | 0..1 |

## RobotState (type 2, 48 bytes): Webots bridge → AI worker

| Offset | Field | Type | Unit |
|---|---|---|---|
| 8 | x | f64 | m |
| 16 | y | f64 | m |
| 24 | heading | f64 | rad |
| 32 | linear_velocity | f64 | m/s |
| 40 | angular_velocity | f64 | rad/s |

## MotorCommand (type 3, 25 bytes): QNX controller → Webots bridge

| Offset | Field | Type | Unit |
|---|---|---|---|
| 8 | left_wheel_velocity | f64 | rad/s |
| 16 | right_wheel_velocity | f64 | rad/s |
| 24 | mode | u8 | 0 Startup, 1 Normal, 2 Degraded, 3 Fallback, 4 Fault, 5 Recovery |

## Validation (receiver side)
A message is rejected (and counted) if it is too short, has a bad magic number,
a different protocol version, an unexpected type, the wrong length for its type,
a NaN or infinite number, an out-of-range enum value, or (AICommand) a confidence
outside 0..1. Decoders never modify their output on failure.

## Freshness
Command age is measured with the QNX controller's own monotonic clock, from the
moment a command is received. Timestamps from the Mac are never compared with
QNX timestamps. (Details in Phase 6.)
