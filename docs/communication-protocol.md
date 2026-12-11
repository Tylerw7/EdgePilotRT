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
| 3 | type | u8 | 1 = AICommand, 2 = RobotState, 3 = MotorCommand, 4 = TelemetryReport |
| 4 | sequence | u32 | sender-assigned, increasing |

## AICommand (type 1, 29 bytes): AI worker → QNX controller

| Offset | Field | Type | Unit |
|---|---|---|---|
| 8 | linear_velocity | f64 | m/s |
| 16 | angular_velocity | f64 | rad/s |
| 24 | mode | u8 | 0 = Drive, 1 = Stop |
| 25 | confidence | f32 | 0..1 |

## RobotState (type 2, 48 bytes): Webots bridge → QNX controller and AI worker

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

## TelemetryReport (type 4, 57 bytes): QNX controller → Webots bridge → dashboard

Sent about 10 times per second by the transmit thread (built by the telemetry
thread). Monitoring only: no control decision depends on it.

| Offset | Field | Type | Unit |
|---|---|---|---|
| 8 | mode | u8 | ControllerMode (as in MotorCommand) |
| 9 | command_age_ms | f64 | ms, -1 = no command yet |
| 17 | loop_period_ms | f64 | ms, average interval over the report window |
| 25 | jitter_max_us | f64 | µs, max \|interval - 10 ms\| over the window |
| 33 | exec_max_us | f64 | µs, max cycle execution time over the window |
| 41 | wake_latency_max_us | f64 | µs, max wake-up latency over the window |
| 49 | deadline_misses | u32 | total since start |
| 53 | commands_accepted | u32 | total AI commands accepted since start |

## Endpoints

| Receiver | Address | Accepts |
|---|---|---|
| QNX controller | UDP 5600 (reached via the VM's public IP and port forwarding) | AICommand, RobotState |
| Webots bridge | its own ephemeral port (QNX replies to it) | MotorCommand, TelemetryReport |
| AI worker | 127.0.0.1:5601 (`--state-port`) | RobotState |
| Dashboard | 127.0.0.1:5602 | forwarded copies of the above, plus `AI took_ms=<ms> seq=<n>` text lines from the AI worker |

QNX sends MotorCommand and TelemetryReport to the most recent sender of
RobotState (the bridge); if no bridge is connected, to the most recent sender
of AICommand.

## Validation (receiver side)
A message is rejected (and counted) if it is too short, has a bad magic number,
a different protocol version, an unexpected type, the wrong length for its type,
a NaN or infinite number, an out-of-range enum value, or (AICommand) a confidence
outside 0..1. Decoders never modify their output on failure.

## Freshness
Command age is measured with the QNX controller's own monotonic clock, from the
moment a command is received. Timestamps from the Mac are never compared with
QNX timestamps. How the age drives the controller's mode is described in
`real-time-design.md` (watchdog state machine).
