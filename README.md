# EdgePilot RT

**Predictable real-time control for AI-powered autonomous robots, on QNX 8.0.**

AI models take an unpredictable amount of time to make a decision: 10 ms one
moment, 300 ms the next, or no answer at all if the process hangs. EdgePilot RT
keeps that unpredictability away from the part of a robot that must never be
late. A **100 Hz controller on QNX 8.0** runs on its own real-time schedule, judges
every AI command by its age, and slows down or stops the robot on its own when
the AI falls behind.

> **AI can be unpredictable without making the whole robot unpredictable.**

Built for the **QNX Global Hackathon 2026, Robotics & Medical** category.
This is a research prototype, not a certified safety system.

**Demo video:** _link added after upload_

![Live dashboard: the AI has stopped, QNX has switched to FALLBACK and stopped the robot, and the 100 Hz loop timing is unaffected](docs/images/dashboard-fallback.png)

*The AI worker has been killed. QNX detected the stale command on its own, entered
FALLBACK and stopped the robot. The QNX loop-timing panel (bottom middle) is
unaffected, with 0 deadline misses.*

---

## Key results

Measured on a QNX 8.0 target (2 vCPUs, QEMU/KVM inside a Google Cloud VM). Full
data and method: [docs/benchmark-results.md](docs/benchmark-results.md).

**The full controller under 100% CPU load (30 s, about 3000 cycles each):**

| Scheduling | Interval jitter p99 | Worst wake-up latency | Deadline misses |
|---|---|---|---|
| Baseline (OS default priority) | 4023 µs | 10.0 ms | **1** |
| **Real-time (SCHED_FIFO 50)** | **72 µs** | **0.95 ms** | **0** |

That's about **55× less jitter** under the same load. The control computation itself takes
under 2 µs (p99), so the difference comes entirely from scheduling.

**Watchdog behaviour (end to end with the Webots robot):**

| Event | Controller response |
|---|---|
| AI process killed | DEGRADED at about 155 ms, **FALLBACK (robot stopped) at about 255 ms**, decided by QNX alone |
| AI restarted | RECOVERY, then NORMAL about **0.25 s** later, after a confirmed healthy stream |
| AI overloaded (150–300 ms per decision) | Stops and **stays stopped**, with no stop-start oscillation (7 mode changes vs 77 in a naive design) |
| Any of the above | **0 deadline misses** in the 100 Hz loop |

---

## How it works

```
 Mac (Apple Silicon)                                       Google Cloud VM → QEMU → QNX 8.0
┌───────────────────────────────────────────┐            ┌──────────────────────────────────┐
│ Webots ─ e-puck robot                     │ RobotState │  EdgePilot RT controller          │
│   ▲         │                             │ ─────────► │                                   │
│   │   Webots bridge ──────────────────────┼────────────┤  receive  (SCHED_FIFO 30)         │
│   │    • robot state out (UDP)            │            │  CONTROL  (SCHED_FIFO 50, 100 Hz) │
│   └─── • applies QNX wheel speeds ◄───────┼────────────┤  transmit (SCHED_FIFO 25)         │
│             │ RobotState (localhost)      │ MotorCmd + │  telemetry (default priority)     │
│             ▼                             │ Telemetry  │                                   │
│        AI worker ─────────────────────────┼──────────► │                                   │
│   (simulated inference, variable delay)   │ AICommand  │                                   │
│                                           │            └──────────────────────────────────┘
│        Live dashboard ◄── bridge/AI (localhost, monitoring only)
└───────────────────────────────────────────┘
```

1. **Webots** simulates an e-puck differential-drive robot in a small warehouse arena.
2. The **Webots bridge** sends the robot's state to the QNX controller and to the AI worker.
3. The **AI worker** makes a driving decision. Its processing time is deliberately
   unpredictable (profiles: fast, normal, slow, overloaded, unavailable), and it sends
   the decision to QNX.
4. The **QNX controller** wakes every 10 ms on an absolute deadline, takes the newest
   command, checks its age **with QNX's own clock**, runs the watchdog state machine,
   and sends wheel speeds to the bridge, which applies them to the robot.
5. A **live dashboard** shows the controller mode, command age, loop timing, AI latency
   and the robot's path.

### Operating modes (watchdog state machine)

| Mode | Wheels | Entered when |
|---|---|---|
| STARTUP | stopped | no command received yet |
| NORMAL | 100% | commands are fresh |
| DEGRADED | 50% | command older than 150 ms |
| FALLBACK | stopped | command older than 250 ms (stale) |
| RECOVERY | 50% | after FALLBACK, a healthy stream resumes (3 commands with no gap over 100 ms) |
| FAULT | stopped | the control loop itself overran a deadline |

The rule is **step down immediately, step up only on evidence.** A single fresh
command never restarts motion, so an overloaded AI can't make the robot lurch.

---

## Where QNX is used

| What | Where |
|---|---|
| Cross-compilation with the QNX SDP 8.0 toolchain (`qcc` / `q++`, `gcc_ntox86_64`) | [`cmake/qnx-x86_64.cmake`](cmake/qnx-x86_64.cmake), [`scripts/build-qnx.sh`](scripts/build-qnx.sh) |
| The real-time controller (runs on QNX 8.0) | [`qnx/controller/`](qnx/controller) |
| SCHED_FIFO priorities, `clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME)`, `mlockall` | [`qnx/scheduler/`](qnx/scheduler) |
| Watchdog state machine | [`qnx/watchdog/`](qnx/watchdog) |
| Receive and transmit threads (UDP via QNX io-sock, `-lsocket`) | [`qnx/communication/`](qnx/communication) |
| Telemetry thread: timing statistics, CSV, health reports | [`qnx/telemetry/`](qnx/telemetry) |
| Platform timing probe and CPU load generator | [`qnx/tools/`](qnx/tools) |
| Unit tests executed **on the QNX target** | [`tests/unit/`](tests/unit) |
| Benchmarks run on the QNX target, raw per-cycle CSVs | [`benchmarks/`](benchmarks) |

**QNX version:** QNX SDP 8.0 (QNX Everywhere license), target QNX 8.0.0 x86_64,
a QEMU image built with `mkqnximage`. Dev host: Ubuntu 24.04 x86_64.

---

## Repository layout

```
qnx/         code that runs on QNX: controller, scheduler, watchdog, communication, telemetry, tools
host/        code that runs on the Mac: ai_worker, webots_bridge, dashboard
shared/      code compiled for BOTH: wire protocol, UDP socket wrapper, lock-free primitives
simulator/   Webots world
tests/unit/  unit tests (host and QNX)
benchmarks/  benchmark scripts and raw results
scripts/     build, run and setup scripts
docs/        design, setup, protocol, testing and benchmark documentation
```

---

## Build and run

The complete step-by-step guide, including the one-time cloud and QNX setup, is
[docs/running-the-demo.md](docs/running-the-demo.md). In short:

**On the Ubuntu dev host (QNX SDP installed):**
```bash
./scripts/build-host.sh && ctest --test-dir build/host   # host build + unit tests
./scripts/build-qnx.sh                                    # cross-compile for QNX
# boot the QNX target (mkqnximage), then:
./scripts/setup-port-forward.sh                           # VM:5600 -> QNX target
ssh -t root@$QNX_IP /tmp/edgepilot_controller             # after copying the binary
```

**On the Mac (Webots installed, `WEBOTS_HOME=/Applications/Webots.app/Contents`):**
```bash
./scripts/build-host.sh
/Applications/Webots.app/Contents/MacOS/webots-controller \
    ./build/host/host/webots_bridge/edgepilot_webots_bridge --qnx $VM_IP:5600
python3 host/dashboard/dashboard.py
./build/host/host/ai_worker/edgepilot_ai_worker --profile normal \
    --target $VM_IP:5600 --state-port 5601 --dashboard-port 5602 --quiet
```

---

## Documentation

| Document | Contents |
|---|---|
| [docs/architecture.md](docs/architecture.md) | Components, processes, threads, data flow, network path |
| [docs/real-time-design.md](docs/real-time-design.md) | Control loop, scheduling, timing, watchdog, rules inside the loop |
| [docs/communication-protocol.md](docs/communication-protocol.md) | Wire format of every message, validation, freshness |
| [docs/testing.md](docs/testing.md) | Unit, integration and end-to-end tests, and how to reproduce them |
| [docs/benchmark-results.md](docs/benchmark-results.md) | Measured timing results, method and limitations |
| [docs/running-the-demo.md](docs/running-the-demo.md) | Exact commands to run the full system |
| [docs/qnx-setup.md](docs/qnx-setup.md) | One-time QNX SDP and cloud VM setup |

---

## Limitations

- The QNX target runs in QEMU inside a cloud VM, so the host's scheduling adds
  noise that QNX cannot control. Results are not bare-metal numbers, and the
  100 Hz target is not claimed as a guaranteed hard real-time deadline.
- The AI worker simulates inference timing; it does not run a neural network.
- Robot position comes from wheel odometry, which drifts slowly.
- The Webots bridge has its own last-resort stop if QNX is unreachable for
  500 ms (network loss), since QNX cannot reach across a broken link.

## License

MIT. See [LICENSE](LICENSE).
