#!/usr/bin/env python3
"""Summarize controller benchmark CSVs into a Markdown table.

Usage: summarize.py <results-dir>
Each CSV row is one control cycle, written by the controller's telemetry thread.
"""
import csv
import glob
import os
import sys

PERIOD_NS = 10_000_000


def pct(sorted_values, p):
    if not sorted_values:
        return 0
    return sorted_values[min(len(sorted_values) - 1, int(p * len(sorted_values)))]


def summarize(path):
    wake, jitter, execution = [], [], []
    misses = skipped = 0
    modes = {}
    with open(path) as f:
        for row in csv.DictReader(f):
            wake.append(int(row["wake_latency_ns"]))
            execution.append(int(row["exec_ns"]))
            interval = int(row["interval_ns"])
            if interval > 0:
                jitter.append(abs(interval - PERIOD_NS))
            misses += int(row["deadline_miss"])
            skipped += int(row["skipped_periods"])
            modes[row["mode"]] = modes.get(row["mode"], 0) + 1
    for values in (wake, jitter, execution):
        values.sort()
    n = len(wake)
    return {
        "cycles": n,
        "wake": (sum(wake) / n / 1e3, pct(wake, 0.99) / 1e3, wake[-1] / 1e3),
        "jitter": (pct(jitter, 0.50) / 1e3, pct(jitter, 0.99) / 1e3, jitter[-1] / 1e3),
        "exec": (pct(execution, 0.99) / 1e3, execution[-1] / 1e3),
        "misses": misses,
        "skipped": skipped,
        "normal_pct": 100.0 * modes.get("NORMAL", 0) / n,
    }


def main():
    results_dir = sys.argv[1]
    print(f"Results: `{results_dir}`\n")
    print("| Run | Cycles | Wake latency avg / p99 / max (µs) | \\|Jitter\\| p50 / p99 / max (µs) "
          "| Exec p99 / max (µs) | Deadline misses | Skipped | Time in NORMAL |")
    print("|---|---|---|---|---|---|---|---|")
    for path in sorted(glob.glob(os.path.join(results_dir, "*.csv"))):
        s = summarize(path)
        name = os.path.splitext(os.path.basename(path))[0]
        w, j, e = s["wake"], s["jitter"], s["exec"]
        print(f"| {name} | {s['cycles']} | {w[0]:.1f} / {w[1]:.1f} / {w[2]:.1f} "
              f"| {j[0]:.1f} / {j[1]:.1f} / {j[2]:.1f} | {e[0]:.1f} / {e[1]:.1f} "
              f"| {s['misses']} | {s['skipped']} | {s['normal_pct']:.1f}% |")


if __name__ == "__main__":
    main()
