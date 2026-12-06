# Benchmark Results

## 1. Platform timing probe (Phase 5.1), 2026-12-05

**Question:** how precisely does QNX wake a 10 ms periodic thread, with and
without real-time priority, on an idle and on a fully loaded system?

**Tool:** `qnx/tools/rt_probe` (empty periodic loop, `clock_nanosleep` with
`TIMER_ABSTIME` on `CLOCK_MONOTONIC`, `mlockall`). Load: `qnx/tools/cpu_hog`
(one busy-loop thread per CPU at default priority).

**Environment:** QNX 8.0.0 x86_64, 2 vCPUs, 1 GB RAM, QEMU/KVM guest on an
Ubuntu 24.04 Google Cloud VM (n2-standard-4, nested virtualization).
Period 10 ms, 1000 cycles (10 s) per run.

| Run | Load | Scheduling | Wake latency avg / p99 / max (µs) | Interval jitter min / p99 / max (µs) | Deadline misses |
|---|---|---|---|---|---|
| A | idle | default (SCHED_RR, prio 10) | 1033.1 / 1106.6 / 1177.9 | -131.3 / +70.0 / +122.5 | 0 |
| B | idle | SCHED_FIFO, prio 50 | 412.7 / 494.5 / 537.1 | -124.7 / +79.3 / +111.2 | 0 |
| C | 2 CPUs 100% busy | default (SCHED_RR, prio 10) | 1911.1 / 4992.9 / 5993.9 | -3994.9 / +3050.8 / +4045.9 | 0 |
| D | 2 CPUs 100% busy | SCHED_FIFO, prio 50 | 830.4 / 886.6 / 914.3 | -92.5 / +59.3 / +94.8 | 0 |

Definitions: wake latency = actual wake time - scheduled wake time;
interval jitter = (time between consecutive wake-ups) - 10 ms;
deadline miss = waking after the next cycle should already have started.

### Findings
- Under full CPU load, default priority (C) let the periodic thread wake up to
  ~6 ms late, with interval jitter of about ±4 ms.
- Under the same load, SCHED_FIFO priority 50 (D) kept interval jitter within
  about ±0.1 ms, roughly 40x smaller than C and comparable to the idle runs.
- No run missed a 10 ms deadline; the probe loop does no work, so this period
  is generous. C's worst-case lateness would matter for heavier or faster loops.

### Limitations
- The target is virtualized twice (QEMU inside a cloud VM), so host scheduling
  can add noise that QNX does not control. These are not bare-metal numbers.
- Each configuration shows a nearly constant wake-up offset (0.4 to 1.0 ms).
  Its cause (likely timer expiry rounding) has not yet been investigated; it
  does not accumulate, because deadlines are absolute.
- Single 10 s run per configuration; Phase 9 repeats runs for confidence.
