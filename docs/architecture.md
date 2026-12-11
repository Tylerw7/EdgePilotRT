# Architecture

## Goal

Separate unpredictable AI decision-making from time-critical robot control, so
that a slow, overloaded or crashed AI cannot change *when* the controller runs,
only *what* it decides to do (slow down, stop, recover).

## Machines and processes

```
 Mac (Apple Silicon, macOS)                           Google Cloud VM (Ubuntu 24.04, x86-64)
┌──────────────────────────────────────────┐        ┌────────────────────────────────────────┐
│ Webots (simulator)                       │        │  iptables: UDP 5600 -> QNX target      │
│  └─ e-puck  <── extern controller ──┐    │        │                                        │
│                                     │    │        │  QEMU/KVM                              │
│ edgepilot_webots_bridge ────────────┘    │  UDP   │  ┌──────────────────────────────────┐  │
│ edgepilot_ai_worker                      │ <────> │  │ QNX 8.0.0 x86_64 (2 vCPUs)       │  │
│ dashboard.py (monitoring only)           │  5600  │  │  edgepilot_controller            │  │
└──────────────────────────────────────────┘        │  └──────────────────────────────────┘  │
                                                    └────────────────────────────────────────┘
```

QNX SDP 8.0 only runs on x86-64 Linux or Windows hosts, so development and the
QNX target live on a cloud VM, while Webots, the AI worker and the dashboard run
natively on the Mac.

| Process | Runs on | Source | Role |
|---|---|---|---|
| `edgepilot_controller` | QNX 8.0 | `qnx/` | Real-time 100 Hz controller and watchdog |
| `edgepilot_webots_bridge` | Mac | `host/webots_bridge/` | Webots extern controller: robot state out, wheel speeds in |
| `edgepilot_ai_worker` | Mac | `host/ai_worker/` | Simulated AI with configurable, unpredictable latency |
| `dashboard.py` | Mac | `host/dashboard/` | Live monitoring window |

## Data flow

```
                 RobotState (≈31 Hz)                    AICommand (20-50 Hz, variable)
  Webots bridge ───────────────────────► QNX ◄──────────────────────────── AI worker
        │  ▲                               │                                   ▲
        │  └──── MotorCommand (100 Hz) ────┤                                   │
        │  ◄──── TelemetryReport (10 Hz) ──┘                                   │
        │                                                                      │
        └──────────── RobotState (localhost:5601) ─────────────────────────────┘
        └──────────── everything above, forwarded (localhost:5602) ──► dashboard ◄── "AI took_ms" (AI worker)
```

| Message | From → To | Port | Purpose |
|---|---|---|---|
| `RobotState` | bridge → QNX | 5600 (via VM) | Robot pose; also tells QNX where to send motor commands |
| `RobotState` | bridge → AI worker | 127.0.0.1:5601 | Input to the AI's decision |
| `AICommand` | AI worker → QNX | 5600 (via VM) | Desired linear/angular velocity |
| `MotorCommand` | QNX → bridge | reply to bridge's port | Wheel speeds plus controller mode, every 10 ms |
| `TelemetryReport` | QNX → bridge | reply to bridge's port | Health summary (monitoring only) |
| forwarded copies | bridge → dashboard | 127.0.0.1:5602 | Monitoring |
| `AI took_ms=…` text | AI worker → dashboard | 127.0.0.1:5602 | AI processing time (monitoring) |

All binary messages use the versioned format in
[communication-protocol.md](communication-protocol.md).

### Why QNX sends motor commands to the bridge, not to the AI

QNX replies to whoever sends `RobotState`, which is the bridge. So when the AI worker
dies, QNX **keeps sending** motor commands, now FALLBACK (wheels 0), straight to
the robot. The stop is decided and delivered by the QNX controller alone; it
does not depend on the AI process that just failed.

### Network path

The Mac always sends first, so its home router accepts the replies (UDP "hole").
QNX never opens a connection to the Mac.

1. Mac → VM public IP, UDP 5600. A Google Cloud firewall rule allows this only from
   the developer's IP (`edgepilot-udp-5600`).
2. VM → QNX target: `scripts/setup-port-forward.sh` installs an iptables DNAT
   rule from the VM's public interface to the QNX target's libvirt address.
3. QNX → back to the sender's address and port. Connection tracking on the VM
   reverses the translation.

## Inside the QNX controller

```
                        edgepilot_controller (one process)
 ┌─────────────────────────────────────────────────────────────────────────────┐
 │ receive (FIFO 30)                      control (FIFO 50, highest)            │
 │  UDP recv, peek type, validate         every 10 ms (absolute deadline):      │
 │  AICommand  ─► CommandMailbox ───────► 1 read newest command and state       │
 │  RobotState ─► StateMailbox   ───────► 2 watchdog state machine (age, streak)│
 │                (wait-free triple       3 wheel speeds × speed scale          │
 │                 buffers)               4 publish OutputFrame (wait-free)     │
 │                                        5 push CycleSample (lock-free ring)   │
 │ transmit (FIFO 25) ◄── OutputBuffer ◄──┘            │                        │
 │  MotorCommand ─► bridge                             ▼                        │
 │  TelemetryReport ─► bridge ◄── TelemetryOut ◄── telemetry (OS default)       │
 │                                                 stats, mode-change log,      │
 │                                                 CSV, summary, 10 Hz reports  │
 └─────────────────────────────────────────────────────────────────────────────┘
```

| Module | Responsibility |
|---|---|
| `qnx/controller` | `ControlLoop` (the periodic loop), `compute_motor_command`, `main` (wiring, options) |
| `qnx/watchdog` | `ModeStateMachine`: pure logic, also unit-tested on the host |
| `qnx/communication` | `CommandReceiver` (receive thread), `MotorTransmitter` (transmit thread), mailboxes |
| `qnx/scheduler` | SCHED_FIFO, absolute sleeps, monotonic clock, `mlockall`, thread-priority reporting |
| `qnx/telemetry` | `Telemetry` thread, `CycleSample` |
| `shared/protocol` | Messages, wire encoding/decoding, sequence filter |
| `shared/net` | RAII UDP socket (QNX, Linux, macOS) |
| `shared/rt` | `TripleBuffer` (wait-free latest value), `SpscRing` (lock-free queue) |

Details: [real-time-design.md](real-time-design.md).

## Fault handling summary

| Fault | Detected by | Response |
|---|---|---|
| AI slow (command older than 150 ms) | QNX watchdog | DEGRADED, 50% speed |
| AI stalled or killed (older than 250 ms) | QNX watchdog | FALLBACK, wheels 0 |
| AI overloaded (irregular 150–300 ms gaps) | QNX watchdog (healthy-streak rule) | Stays in FALLBACK until the stream is healthy again |
| AI restarted (sequence numbers start at 1) | Sequence filter | Resync after the stream went stale; RECOVERY, then NORMAL |
| Garbage, wrong version, NaN, wrong size | Wire decoder | Message rejected and counted |
| Duplicate or out-of-order command | Sequence filter | Rejected and counted |
| Control loop overruns a deadline | Control loop timing | FAULT, wheels 0 for 1 s of clean cycles |
| Network to QNX lost | Bridge (no MotorCommand for 500 ms) | Bridge stops the wheels locally |

## Build structure

One CMake project, built two ways:

- `scripts/build-qnx.sh`: `cmake/qnx-x86_64.cmake` toolchain, so the QNX controller,
  tools and tests are built into `build/qnx/`.
- `scripts/build-host.sh`: native compiler, so the AI worker, bridge (only when
  `WEBOTS_HOME` is set) and tests are built into `build/host/`.

`shared/` and `qnx/watchdog` are compiled for both, which is how the same
protocol and watchdog code is tested on the Mac or Linux and on QNX.
