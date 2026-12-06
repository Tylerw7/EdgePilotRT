# Real-Time Design

## Goal
Run a 100 Hz control loop on QNX 8.0 whose timing does not depend on the AI
worker, the network, logging, or other load on the system.

## Threads
| Thread | Scheduling (default) | Job |
|---|---|---|
| control | SCHED_FIFO 50 | periodic 10 ms loop: read command, choose mode, compute wheel speeds, publish outputs, record timing |
| receive | SCHED_FIFO 30 | receive and validate UDP AICommands, publish the newest |
| transmit | SCHED_FIFO 25 | send the newest MotorCommand over UDP |
| telemetry | OS default (10) | statistics, status lines, CSV, summary |

`--rt-priority P` sets the control priority (receive = P-20, transmit = P-25).
`--rt-priority 0` leaves every thread at the OS default: the benchmark baseline.
Each thread prints the policy and priority the OS actually applied; a failed
request is reported, never silently ignored.

## Timing mechanism
- `clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, ...)` with absolute
  deadlines: `next = previous deadline + 10 ms`. Relative sleeps would let
  small errors accumulate into drift.
- `CLOCK_MONOTONIC` never jumps, so durations and command ages are always valid.
- On overrun, the loop skips missed periods instead of bursting to catch up,
  and records how many it skipped.

## Rules inside the control loop
- No locks: commands arrive through a wait-free triple buffer; outputs leave
  through another. A mutex shared with a lower-priority thread could cause
  priority inversion.
- No printing, file I/O or socket calls. On QNX, socket calls are serviced by
  the io-sock network manager, so network I/O lives in the transmit thread.
- No heap allocation. Buffers are created before the loop starts, and
  `mlockall` keeps memory resident to avoid page-fault delays.
- Timing samples go to a lock-free ring buffer. If telemetry falls behind,
  samples are dropped and counted; the loop never waits.

## Fallback logic (current)
- Command age = QNX receive time to now, measured on QNX's clock only.
- age <= 250 ms: NORMAL (wheel speeds from the command).
- age > 250 ms: FALLBACK (wheels 0).
- Phase 6 adds DEGRADED (slow down before stopping) and RECOVERY.

## Measured results
See `benchmark-results.md`: under full CPU load, SCHED_FIFO kept p99 interval
jitter at 72 µs with no deadline misses, while baseline scheduling reached
4 ms p99 jitter and missed a deadline.

## Limitations
The QNX target runs in QEMU inside a cloud VM; host scheduling adds noise QNX
cannot control. A 100 Hz target is not claimed as a guaranteed hard real-time
deadline for this environment.
