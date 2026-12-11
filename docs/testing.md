# Testing

Three layers: unit tests (host **and** QNX), integration tests against the real
controller on QNX, and end-to-end scenarios with the Webots robot. Timing
benchmarks are documented separately in [benchmark-results.md](benchmark-results.md).

## 1. Unit tests

All in `tests/unit/`, using a tiny `CHECK` macro (`check.hpp`) because `assert()`
is compiled out in Release builds.

| Test | What it checks | Host | QNX |
|---|---|---|---|
| `test_wire` | Exact byte layout, round trips of all 4 message types, and rejection of too-short, wrong-size, bad magic, bad version, wrong type, NaN and bad enum. Output untouched on failure. | ✓ | ✓ |
| `test_sequence_filter` | Accept newer, reject duplicate and older, accept gaps, resync after a stale stream | ✓ | ✓ |
| `test_triple_buffer` | Latest-value semantics, and **200,000 concurrent writes** with no torn reads and no going backwards | ✓ | ✓ |
| `test_spsc_ring` | FIFO order, drop-and-count when full, 200,000 items across two threads, in order | ✓ | ✓ |
| `test_mode_state_machine` | Every transition, the hysteresis streaks, the overloaded-AI pattern staying in FALLBACK, recovery interruption, FAULT and its clearing | ✓ | ✓ |
| `test_ai_worker` | Profile parsing, policy decisions, minimum workload duration | ✓ | n/a |
| `test_motor_math` | Differential-drive kinematics, speed scaling, clamping, stop on scale 0 or a STOP command | n/a | ✓ |

**Run on the host:**
```bash
./scripts/build-host.sh && ctest --test-dir build/host --output-on-failure
```

**Run on QNX** (the same sources, cross-compiled):
```bash
./scripts/build-qnx.sh
IP=$(cd ~/qnxvm && mkqnximage --getip)
for t in test_wire test_sequence_filter test_triple_buffer test_spsc_ring \
         test_mode_state_machine test_motor_math; do
  scp -q build/qnx/tests/unit/$t root@$IP:/tmp/ && ssh root@$IP /tmp/$t
done
```
Each prints `... tests passed`.

## 2. Integration tests (controller on QNX)

### 2.1 Protocol and fallback, from a scripted sender
`scripts/send_test_commands.py <qnx-ip>` speaks the wire format from Python and
runs four scenarios against a running controller:

| Scenario | Expected | Observed (2026-11-29) |
|---|---|---|
| 2 s of valid commands | NORMAL, differential wheel speeds | NORMAL, L 2.29 / R 3.56 rad/s (matches the kinematics) |
| Garbage, a duplicate, an old sequence | All rejected, mode unchanged | `rejected_invalid=1`, `rejected_old=2`, still NORMAL |
| 1 s of silence | FALLBACK, wheels 0 | FALLBACK at a command age of 250 ms, L/R 0.00 |
| Sender "restarts" at sequence 1 | Resync, back to driving | `resyncs=1`, NORMAL |

### 2.2 AI worker over the internet
AI worker on the Mac → Google Cloud → QNX (`--target VM_IP:5600`):

| AI profile | Expected | Observed (2026-12-05 / 12-11) |
|---|---|---|
| normal (20–60 ms) | NORMAL | NORMAL; `peer` = the Mac's public IP |
| slow (80–150 ms) | NORMAL (under 150 ms) | NORMAL |
| overloaded (150–300 ms) | DEGRADED/FALLBACK, then stay stopped | 7 transitions in total, stayed in FALLBACK |
| Worker killed (Ctrl+C) | FALLBACK within about 250 ms | FALLBACK at 251–260 ms |
| unavailable (alive, silent) | FALLBACK | FALLBACK |

The control loop's `cycles` rose by about 100 per second throughout, with 0 deadline misses.

## 3. End-to-end scenarios (Webots robot driven by QNX)

Setup as in [running-the-demo.md](running-the-demo.md). These correspond to the
test plan's Tests A–F:

| Test | Action | Expected | Observed (2026-12-11) |
|---|---|---|---|
| A Normal AI | `--profile normal` | Robot drives; NORMAL | ✓ drives, turns back near 1 m |
| B Variable latency | normal/slow profiles | Loop timing unaffected | ✓ |jitter| p99 about 200 µs, 0 misses |
| C AI overload | `--profile overloaded` | Robot stops and stays stopped; loop unaffected | ✓ FALLBACK for the whole run, 0 misses |
| D AI termination | Ctrl+C the worker | Robot stops via QNX (not the bridge) | ✓ FALLBACK at about 255 ms; bridge shows QNX mode FALLBACK, not LINK LOST |
| E Stale commands | old and duplicate sequences | Rejected | ✓ (2.1) |
| F Network interruption | block UDP between the Mac and the VM | Bridge stops the wheels after 500 ms; the QNX loop keeps its timing | Not yet run as a separate test; the bridge's 500 ms stop is implemented (`host/webots_bridge`) |

Dashboard screenshots of A/D/recovery: `docs/images/`.

## 4. Benchmarks
- `qnx/tools/rt_probe` + `qnx/tools/cpu_hog`: platform timing (section 1 of the results)
- `benchmarks/scripts/run-controller-benchmark.sh` + `summarize.py`: the full
  controller, baseline vs real-time, idle vs loaded (section 2)

Both are fully scripted and write raw data, so they can be repeated exactly.

## Reproducing a failing case
Every controller run can write a per-cycle CSV (`--csv /tmp/run.csv`) with timing,
command age, mode and the transition reason for each cycle. The mode-change lines
in the console name the reason for every transition (for example
`NORMAL -> DEGRADED (command aging, command age 158 ms)`).
