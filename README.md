# EdgePilot RT

**Predictable real-time control for AI-powered autonomous robots.**

AI workloads have unpredictable execution times. EdgePilot RT separates slow, unpredictable
AI decision-making from a time-critical robot controller running on **QNX 8.0**, so that
when the AI is slow or unavailable, the controller keeps its schedule, rejects stale
commands and falls back to safe behavior.

Built for the QNX Global Hackathon 2026 (Robotics & Medical). This is a research
prototype, not a certified safety system.

## Architecture

| Component | Runs on | Location |
|---|---|---|
| Real-time controller | QNX 8.0 target | `qnx/` |
| AI decision worker | macOS / Linux host | `host/ai_worker/` |
| Webots bridge and dashboard | macOS host | `host/` |
| Shared message protocol | both | `shared/protocol/` |
| Simulation world | Webots | `simulator/` |

## Status

- [x] Phase 0: QNX SDP 8.0 environment verified
- [x] Phase 1: Project foundation (CMake cross-compile, starter components)
- [x] Phase 2: Webots robot simulation
- [x] Phase 3: AI worker
- [x] Phase 4: Communication protocol
- [x] Phase 5: QNX real-time controller (see docs/real-time-design.md, docs/benchmark-results.md)
- [ ] Phase 6: Watchdog and fallback
- [ ] Phase 7–10: Integration, dashboard, benchmarks, submission

## QNX details

| Item | Value |
|---|---|
| QNX SDP | 8.0 (QNX Everywhere license) |
| Target | QNX 8.0.0 x86_64, QEMU image built with `mkqnximage` |
| Toolchain | `qcc` / `q++` (`gcc_ntox86_64`) via `cmake/qnx-x86_64.cmake` |
| Dev host | Ubuntu 24.04 x86_64 |

Full environment setup: [docs/qnx-setup.md](docs/qnx-setup.md)

## Build and run

QNX controller (on the Ubuntu dev host with QNX SDP installed):

```bash
./scripts/build-qnx.sh     # cross-compiles into build/qnx/
./scripts/run-qnx.sh       # copies the controller to the QNX target and runs it
```

Host components:

```bash
./scripts/build-host.sh    # builds into build/host/
./build/host/host/ai_worker/edgepilot_ai_worker
```

Simulation: open `simulator/worlds/qnx_project.wbt` in Webots.

## License

MIT. See [LICENSE](LICENSE).
