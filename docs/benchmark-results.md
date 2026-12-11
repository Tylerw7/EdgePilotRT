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

## 2. Full controller benchmark (Phase 5.3), 2026-12-05

**Question:** does the complete controller (receive, control, transmit and
telemetry threads) keep its 10 ms timing under heavy CPU load, with and without
real-time scheduling?

**Setup:** same environment as section 1. AI worker on the Mac sending
`normal`-profile commands over the internet for the whole run. 30 s per run
(about 3000 cycles). CPU load: `cpu_hog`, one busy thread per CPU, default
priority. Raw data: `benchmarks/results/20261206-031928/` (one per-cycle CSV per run; the console logs are not committed).
Scripts: `benchmarks/scripts/run-controller-benchmark.sh`, `summarize.py`.

| Run | Scheduling | Load | Wake latency avg / p99 / max (µs) | \|Jitter\| p50 / p99 / max (µs) | Exec p99 / max (µs) | Deadline misses | Skipped periods | Time in NORMAL |
|---|---|---|---|---|---|---|---|---|
| 1 | baseline (all threads OS default) | idle | 644.2 / 756.0 / 824.5 | 25.9 / 138.7 / 225.1 | 1.6 / 30.5 | 0 | 0 | 100.0% |
| 2 | real-time (control FIFO 50) | idle | 405.8 / 475.5 / 1027.2 | 13.4 / 85.7 / 598.6 | 1.6 / 20.4 | 0 | 0 | 100.0% |
| 3 | baseline (all threads OS default) | 2 CPUs 100% busy | 2337.3 / 5026.2 / 10013.4 | 970.8 / 4023.1 / 5005.8 | 1.5 / 21.1 | **1** | 1 | 100.0% |
| 4 | real-time (control FIFO 50) | 2 CPUs 100% busy | 854.7 / 913.8 / 953.2 | 8.9 / 72.3 / 102.6 | 1.4 / 4.2 | 0 | 0 | 100.0% |

Deadline miss (controller definition): a cycle that finishes after the next
cycle's scheduled start. After an overrun the loop skips the missed periods
rather than running cycles back to back.

### Findings
- Under load with baseline scheduling (run 3), one cycle woke 10 ms late and
  missed its deadline; p99 jitter was 4.0 ms.
- Under the same load with real-time scheduling (run 4), there were no misses,
  p99 jitter was 72 µs (about 55x lower than run 3) and the worst wake-up was
  under 1 ms. That is as steady as the idle runs.
- The control computation itself takes under 2 µs (p99) in every run, so the
  timing differences come from scheduling, not from the work being done.

### Limitations
- The controller stayed in NORMAL 100% of the time in every run: the 250 ms
  command timeout is far larger than the delays the load caused. Baseline's
  timing degraded, but its mode decisions did not.
- Run 2 contains a single outlier (wake max 1027 µs, jitter max 599 µs) while
  its p99 values remain low; most likely noise from the virtualization layers.
- One 30 s run per configuration; repetitions are planned for Phase 9.
- Same double-virtualization caveat as section 1.

## 3. Watchdog behaviour, end to end (Phases 6–7), 2026-12-11

**Setup:** full system: Webots bridge and AI worker on the Mac, controller on
QNX (SCHED_FIFO 50), commands over the internet. AI profiles switched by hand.
Source: controller console output (mode-change lines and summaries).

### Oscillation under an overloaded AI (150–300 ms per decision)
Same scenario for both (15 s normal, 15 s overloaded, 3 s pause, 10 s normal):

| State machine version | Mode changes | Behaviour while overloaded |
|---|---|---|
| Step up on any single fresh command | 77 | speed flipped between 100%, 50% and 0 several times per second |
| Step up only on a healthy streak (final) | **7** | NORMAL → DEGRADED → FALLBACK, then stayed stopped until the AI was healthy again |

### Reaction times (final version, robot in Webots)
| Event | Observed |
|---|---|
| AI killed: NORMAL → DEGRADED | at a command age of 155–160 ms |
| AI killed: DEGRADED → FALLBACK (wheels 0) | at a command age of 255–260 ms |
| AI restarted: FALLBACK → RECOVERY → NORMAL | NORMAL 0.24–0.26 s after RECOVERY |
| Overloaded AI for about 18 s | stayed in FALLBACK the whole time |

The transition ages exceed the 150 / 250 ms thresholds by up to one control
period (10 ms), because the mode is evaluated once per cycle.

Across a 255 s end-to-end run including kills, restarts and overload: 0 deadline
misses, 0 dropped samples, 0 send failures, |jitter| p99 205 µs, execution time
p99 3.2 µs.
