# Real-Time Design

## Goal
Run a 100 Hz control loop on QNX 8.0 whose timing does not depend on the AI
worker, the network, logging, or other load on the system, and which decides
on its own when AI commands can no longer be trusted.

## Threads
| Thread | Scheduling (default) | Job |
|---|---|---|
| control | SCHED_FIFO 50 | periodic 10 ms loop: read command and state, run the watchdog, compute wheel speeds, publish outputs, record timing |
| receive | SCHED_FIFO 30 | receive and validate UDP datagrams; publish the newest AICommand and RobotState |
| transmit | SCHED_FIFO 25 | send the newest MotorCommand (and TelemetryReport) over UDP |
| telemetry | OS default (10) | statistics, mode-change log, status lines, CSV, summary, 10 Hz health reports |

`--rt-priority P` sets the control priority (receive = P-20, transmit = P-25).
`--rt-priority 0` leaves every thread at the OS default: the benchmark baseline.
Each thread prints the policy and priority the OS actually applied
(`[sched] control SCHED_FIFO priority 50`); a failed request is reported, never
silently ignored.

## Timing mechanism
- `clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, ...)` with absolute
  deadlines: `next = previous deadline + 10 ms`. Relative sleeps would let
  small errors accumulate into drift.
- `CLOCK_MONOTONIC` never jumps, so durations and command ages are always valid.
- On overrun, the loop skips missed periods instead of bursting to catch up,
  and records how many it skipped.

### Measured quantities (per cycle)
| Metric | Definition |
|---|---|
| Wake latency | actual wake time - scheduled wake time |
| Interval | time between consecutive wake-ups (target 10.000 ms) |
| Jitter | interval - 10 ms |
| Execution time | time from wake-up to the end of the cycle's work |
| Deadline miss | the cycle *finishes* after the next cycle's scheduled start |
| Command age | QNX receive time of the newest command to now, on QNX's clock |

## Rules inside the control loop
- **No locks.** Commands and robot state arrive through wait-free triple buffers;
  outputs leave through another. A mutex shared with a lower-priority thread could
  cause priority inversion.
- **No printing, file I/O or socket calls.** On QNX, socket calls are serviced by
  the io-sock network manager (a separate process), so network I/O lives in the
  transmit thread.
- **No heap allocation.** Buffers are created before the loop starts, and
  `mlockall` keeps memory resident to avoid page-fault delays.
- **Never waits for telemetry.** Timing samples go to a lock-free ring buffer. If
  telemetry falls behind, samples are dropped and counted.

## Watchdog state machine (`qnx/watchdog`)

Pure logic (no clock, I/O or allocation), called once per cycle with the
command age, whether a new command arrived, and whether the previous cycle
overran.

```
            age > 150 ms                         age > 250 ms
 NORMAL ───────────────────────► DEGRADED ───────────────────────► FALLBACK
 100%   ◄─────────────────────── 50%                              stopped
         3 healthy commands                                           │
                                                3 healthy commands    │
 NORMAL ◄──── 5 more healthy commands ──── RECOVERY (50%) ◄───────────┘
                                             │ age > 250 ms
                                             └──────────────► FALLBACK

 any mode ── control loop overran ──► FAULT (stopped) ── 100 clean cycles ──► FALLBACK
```

- **Step down immediately; step up only on evidence.** A "healthy" command is one
  that arrives without the age ever exceeding 100 ms since the previous one.
  Moving to a faster mode needs a streak of them.
- A stale or isolated fresh command never restarts motion. In an earlier
  version, each single fresh command allowed a step up, and an overloaded AI
  produced 77 mode changes in about 20 s. With the streak rule the same test
  produced 7, and the robot stayed stopped (see `testing.md`).
- FALLBACK and FAULT are decided by QNX alone; the AI never has to report
  that it failed.

| Parameter | Default | Meaning |
|---|---|---|
| `degraded_after_ns` | 150 ms | NORMAL → DEGRADED |
| `stale_after_ns` | 250 ms | → FALLBACK (also used for sequence resync) |
| `healthy_gap_ns` | 100 ms | max gap inside a healthy streak |
| `confirm_commands` | 3 | streak to step up from DEGRADED or FALLBACK |
| `recovery_commands` | 5 | streak to leave RECOVERY |
| `reduced_speed_scale` | 0.5 | speed in DEGRADED and RECOVERY |
| `fault_clear_cycles` | 100 | clean cycles to leave FAULT |

## Sequence numbers and restarts
AI commands carry increasing sequence numbers. While the stream is live,
duplicates and older numbers are rejected. If the stream has gone stale and a
lower number arrives, the AI is assumed to have restarted and the filter
resynchronizes (`shared/protocol/include/edgepilot/sequence_filter.hpp`).

## Measured results
See `benchmark-results.md`. Under full CPU load, SCHED_FIFO kept p99 interval
jitter at 72 µs with no deadline misses, while baseline scheduling reached
4 ms p99 jitter and missed a deadline. The control computation takes under
2 µs (p99).

## Limitations
The QNX target runs in QEMU inside a cloud VM; host scheduling adds noise QNX
cannot control (occasional isolated jitter spikes of 1–3 ms, none causing a
deadline miss in our runs). A 100 Hz target is not claimed as a guaranteed hard
real-time deadline for this environment.
