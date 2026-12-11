#!/usr/bin/env python3
"""EdgePilot RT live dashboard (Phase 8).

Listens on 127.0.0.1:5602 for:
  - RobotState, MotorCommand and TelemetryReport messages forwarded by the Webots bridge
  - "AI took_ms=..." lines from the AI worker
Monitoring only: it is not part of the real-time control path.

Usage: python3 host/dashboard/dashboard.py [--port 5602] [--window 30]
"""
import argparse
import collections
import math
import socket
import struct
import time

import matplotlib.pyplot as plt
from matplotlib.animation import FuncAnimation

HEADER = struct.Struct(">HBBI")
STATE = struct.Struct(">HBBIddddd")         # type 2, 48 bytes
MOTOR = struct.Struct(">HBBIddB")           # type 3, 25 bytes
TELEMETRY = struct.Struct(">HBBIBdddddII")  # type 4, 57 bytes
MAGIC, VERSION = 0x4550, 1

MODES = ["STARTUP", "NORMAL", "DEGRADED", "FALLBACK", "FAULT", "RECOVERY"]
LEVELS = ["FAULT", "FALLBACK", "STARTUP", "RECOVERY", "DEGRADED", "NORMAL"]  # bottom -> top
COLORS = {"STARTUP": "#757575", "NORMAL": "#2e7d32", "DEGRADED": "#ef6c00",
          "FALLBACK": "#c62828", "FAULT": "#6a1b9a", "RECOVERY": "#f9a825", "-": "#757575"}


class Series:
    """A rolling time series covering the last `window` seconds."""

    def __init__(self, window):
        self.window = window
        self.t = collections.deque()
        self.v = collections.deque()

    def add(self, t, v):
        self.t.append(t)
        self.v.append(v)

    def trim(self, now):
        while self.t and self.t[0] < now - self.window:
            self.t.popleft()
            self.v.popleft()

    def max(self, default):
        finite = [x for x in self.v if not math.isnan(x)]
        return max(finite) if finite else default


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--port", type=int, default=5602)
    parser.add_argument("--window", type=float, default=30.0, help="seconds of history to show")
    args = parser.parse_args()

    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.bind(("127.0.0.1", args.port))
    sock.setblocking(False)

    w = args.window
    mode_s, age_s, jitter_s, exec_s, ai_s = (Series(w) for _ in range(5))
    path = collections.deque(maxlen=4000)
    latest = {"mode": "-", "age": None, "period": 0.0, "wake": 0.0, "misses": 0, "accepted": 0,
              "wheels": (0.0, 0.0), "pos": (0.0, 0.0), "telemetry_at": None}
    t0 = time.monotonic()

    # ---------- layout ----------
    fig = plt.figure(figsize=(15, 8.5))
    fig.canvas.manager.set_window_title("EdgePilot RT - live dashboard")
    grid = fig.add_gridspec(3, 3, height_ratios=[0.35, 1, 1], hspace=0.45, wspace=0.3)

    ax_status = fig.add_subplot(grid[0, :])
    ax_status.axis("off")
    status = ax_status.text(0.5, 0.5, "waiting for data...", ha="center", va="center", fontsize=15,
                            family="monospace", color="white",
                            bbox=dict(boxstyle="round,pad=0.7", facecolor=COLORS["-"], edgecolor="none"))

    ax_path = fig.add_subplot(grid[1:, 0])
    ax_path.set_title("Robot path (odometry, start = 0,0)")
    ax_path.set_xlim(-1.6, 1.6)
    ax_path.set_ylim(-1.6, 1.6)
    ax_path.set_aspect("equal")
    ax_path.grid(alpha=0.3)
    ax_path.add_patch(plt.Circle((0, 0), 1.0, fill=False, ls=":", color="gray"))
    path_line, = ax_path.plot([], [], color="#1565c0", lw=1.5)
    robot_dot, = ax_path.plot([], [], "o", ms=11, color=COLORS["-"])

    ax_mode = fig.add_subplot(grid[1, 1])
    ax_mode.set_title("QNX controller mode")
    ax_mode.set_yticks(range(len(LEVELS)))
    ax_mode.set_yticklabels(LEVELS)
    ax_mode.set_ylim(-0.5, len(LEVELS) - 0.5)
    ax_mode.grid(alpha=0.3)
    mode_line, = ax_mode.step([], [], where="post", color="#37474f", lw=2)

    ax_age = fig.add_subplot(grid[1, 2])
    ax_age.set_title("AI command age at QNX (ms, capped at 600)")
    ax_age.axhline(150, ls="--", color=COLORS["DEGRADED"], lw=1, label="DEGRADED > 150 ms")
    ax_age.axhline(250, ls="--", color=COLORS["FALLBACK"], lw=1, label="FALLBACK > 250 ms")
    ax_age.legend(loc="upper left", fontsize=8)
    ax_age.grid(alpha=0.3)
    age_line, = ax_age.plot([], [], color="#1565c0", lw=1.5)

    ax_loop = fig.add_subplot(grid[2, 1])
    ax_loop.set_title("QNX 100 Hz loop, per 100 ms (µs)")
    ax_loop.grid(alpha=0.3)
    jitter_line, = ax_loop.plot([], [], color="#6a1b9a", lw=1.5, label="max |jitter|")
    exec_line, = ax_loop.plot([], [], color="#00897b", lw=1.5, label="max execution time")
    ax_loop.legend(loc="upper left", fontsize=8)

    ax_ai = fig.add_subplot(grid[2, 2])
    ax_ai.set_title("AI processing time (ms)")
    ax_ai.axhline(250, ls="--", color=COLORS["FALLBACK"], lw=1)
    ax_ai.grid(alpha=0.3)
    ai_line, = ax_ai.plot([], [], ".", color="#ef6c00", ms=4)

    # ---------- data ----------
    def handle(data, now):
        if data.startswith(b"AI "):
            for part in data.decode(errors="ignore").split():
                if part.startswith("took_ms="):
                    ai_s.add(now, float(part[len("took_ms="):]))
            return
        if len(data) < HEADER.size:
            return
        magic, version, mtype, _ = HEADER.unpack_from(data)
        if magic != MAGIC or version != VERSION:
            return
        if mtype == 2 and len(data) == STATE.size:
            _, _, _, _, x, y, _, _, _ = STATE.unpack(data)
            path.append((x, y))
            latest["pos"] = (x, y)
        elif mtype == 3 and len(data) == MOTOR.size:
            _, _, _, _, left, right, _ = MOTOR.unpack(data)
            latest["wheels"] = (left, right)
        elif mtype == 4 and len(data) == TELEMETRY.size:
            (_, _, _, _, mode, age, period, jitter, exe, wake, misses, accepted) = TELEMETRY.unpack(data)
            name = MODES[mode] if mode < len(MODES) else "-"
            latest.update(mode=name, age=age if age >= 0 else None, period=period, wake=wake,
                          misses=misses, accepted=accepted, telemetry_at=now)
            mode_s.add(now, LEVELS.index(name) if name in LEVELS else float("nan"))
            age_s.add(now, min(age, 600.0) if age >= 0 else float("nan"))
            jitter_s.add(now, jitter)
            exec_s.add(now, exe)

    def update(_frame):
        now = time.monotonic() - t0
        while True:
            try:
                data, _ = sock.recvfrom(256)
            except BlockingIOError:
                break
            handle(data, now)

        for series in (mode_s, age_s, jitter_s, exec_s, ai_s):
            series.trim(now)

        mode_line.set_data(list(mode_s.t), list(mode_s.v))
        age_line.set_data(list(age_s.t), list(age_s.v))
        jitter_line.set_data(list(jitter_s.t), list(jitter_s.v))
        exec_line.set_data(list(exec_s.t), list(exec_s.v))
        ai_line.set_data(list(ai_s.t), list(ai_s.v))
        for ax in (ax_mode, ax_age, ax_loop, ax_ai):
            ax.set_xlim(now - w, now)
        ax_age.set_ylim(0, 620)
        ax_loop.set_ylim(0, max(300, jitter_s.max(0) * 1.2, exec_s.max(0) * 1.2))
        ax_ai.set_ylim(0, max(350, ai_s.max(0) * 1.15))

        if path:
            xs, ys = zip(*path)
            path_line.set_data(xs, ys)
            robot_dot.set_data([xs[-1]], [ys[-1]])

        fresh = latest["telemetry_at"] is not None and now - latest["telemetry_at"] < 1.0
        mode = latest["mode"] if fresh else "-"
        robot_dot.set_color(COLORS.get(mode, COLORS["-"]))
        if fresh:
            age = "  -  " if latest["age"] is None else f"{latest['age']:5.0f}"
            left, right = latest["wheels"]
            status.set_text(
                f"QNX mode: {mode:<8}   command age: {age} ms   wheels L {left:5.2f}  R {right:5.2f}\n"
                f"loop period {latest['period']:.3f} ms   wake latency max {latest['wake']:6.1f} µs   "
                f"deadline misses: {latest['misses']}   AI commands accepted: {latest['accepted']}")
        else:
            status.set_text("no telemetry from QNX (is the controller running and the bridge connected?)")
        status.get_bbox_patch().set_facecolor(COLORS.get(mode, COLORS["-"]))
        return []

    _anim = FuncAnimation(fig, update, interval=100, cache_frame_data=False)  # keep a reference
    plt.show()


if __name__ == "__main__":
    main()
