#!/usr/bin/env python3
"""
plot_intermiss.py - COE661 task 6: histogram of inter-cache-miss time

Reads the CSV written by spike_sc_miss (time_ns,cache,type,addr), computes the
time between consecutive misses (1 GHz clock -> 1 ns = 1 cycle) and plots a
normalized histogram, with a "memoryless exponential" curve of the same mean
for comparison (as in the course slides).

Usage:
  python3 plot_intermiss.py mess_misses.csv
  python3 plot_intermiss.py mess_misses.csv --cache 'D$' --type R --out dcache_reads.png
  python3 plot_intermiss.py cache_misses.csv --cache 'I$'
Options:
  --cache   D$ | I$ | all        which cache's misses (default D$)
  --type    R | W | all          reads, writes or both (default all)
  --start / --end <ns>           only use misses inside this time window
  --xmax    <cycles>             x-axis limit (default: 99th percentile)
  --title   <text>               plot title
  --out     <file.png>           output image (default: <csv>_<cache>_<type>.png)
"""
import argparse
import csv
import sys

import numpy as np
import matplotlib
matplotlib.use("Agg")                      # no display in Docker: write PNG files
import matplotlib.pyplot as plt


def main():
    p = argparse.ArgumentParser()
    p.add_argument("csv")
    p.add_argument("--cache", default="D$")
    p.add_argument("--type", default="all", choices=["R", "W", "all"])
    p.add_argument("--start", type=int, default=None)
    p.add_argument("--end", type=int, default=None)
    p.add_argument("--xmax", type=int, default=None)
    p.add_argument("--title", default=None)
    p.add_argument("--out", default=None)
    p.add_argument("--logy", action="store_true",
                   help="log-scale y axis (shows small bars next to a big spike)")
    a = p.parse_args()

    # ---- 1. Load the miss times ----
    times = []
    with open(a.csv) as f:
        for row in csv.DictReader(f):
            if a.cache != "all" and row["cache"] != a.cache:
                continue
            if a.type != "all" and row["type"] != a.type:
                continue
            t = int(row["time_ns"])
            if a.start is not None and t < a.start:
                continue
            if a.end is not None and t > a.end:
                continue
            times.append(t)

    if len(times) < 2:
        sys.exit("Not enough misses selected to compute inter-arrival times.")

    # ---- 2. Inter-arrival times (cycles @ 1 GHz) ----
    times = np.sort(np.array(times, dtype=np.int64))
    gaps = np.diff(times)                  # time between consecutive misses

    mean = gaps.mean()
    std = gaps.std()
    cv = std / mean if mean > 0 else float("nan")   # exponential (memoryless) -> CV = 1
    print(f"misses: {len(times)}   intervals: {len(gaps)}")
    print(f"mean = {mean:.2f} cycles   median = {np.median(gaps):.0f}   "
          f"min = {gaps.min()}   max = {gaps.max()}")
    print(f"std = {std:.2f}   CV = std/mean = {cv:.2f}   (exponential/memoryless: CV = 1)")
    values, counts = np.unique(gaps, return_counts=True)
    top = np.argsort(counts)[::-1][:5]

    # Shape tests (CV alone is not enough: a few long gaps can make CV ~ 1)
    top2_share = counts[top[:2]].sum() / len(gaps)          # concentration on 2 values
    xs = np.sort(gaps).astype(float)
    n = len(xs)
    F = 1.0 - np.exp(-xs / mean)                             # exponential CDF, same mean
    ks = max(np.max(np.arange(1, n + 1) / n - F),            # Kolmogorov-Smirnov distance
             np.max(F - np.arange(0, n) / n))
    print(f"KS distance to exponential = {ks:.3f}   (0 = identical, ~1 = completely different)")
    print(f"top-2 gap values cover {top2_share:.1%} of intervals")
    print("most common gaps (cycles: share): " +
          ", ".join(f"{values[i]}: {counts[i] / len(gaps):.1%}" for i in top))

    # ---- 3. Histogram (1-cycle bins, normalized like the slides) ----
    # Default x-range: 90th percentile, capped at 400 cycles, so 1-cycle bars stay
    # visible. The rare long gaps beyond it are reported, not drawn.
    xmax = a.xmax if a.xmax else min(int(np.percentile(gaps, 90)) + 1, 400)
    xmax = max(xmax, 10)
    beyond = np.mean(gaps > xmax)
    print(f"x-axis 0..{xmax} cycles; {beyond:.1%} of intervals are longer (not shown)")
    bins = np.arange(0, xmax + 2) - 0.5    # one bin per integer cycle count
    weights = np.ones_like(gaps, dtype=float) / len(gaps)

    fig, ax = plt.subplots(figsize=(9, 5))
    ax.hist(gaps, bins=bins, weights=weights, color="#1f77b4", label="measured")

    # Memoryless exponential with the same mean: P(k) ~ lambda * exp(-lambda k)
    lam = 1.0 / mean
    k = np.arange(0, xmax + 1)
    ax.plot(k, lam * np.exp(-lam * k), color="red", lw=2,
            label=f"memoryless exponential (mean {mean:.1f})")

    ax.set_xlim(-0.5, xmax + 0.5)
    if a.logy:
        ax.set_yscale("log")
    ax.set_xlabel("Inter-arrival time between cache misses (cycles @ 1 GHz)")
    ax.set_ylabel("Fraction of intervals")
    sel = f"{a.cache} {'reads' if a.type == 'R' else 'writes' if a.type == 'W' else 'misses'}"
    ax.set_title(a.title or f"{sel} - {a.csv}")
    ax.legend()
    ax.text(0.98, 0.70,
            f"misses: {len(times)}\nmean: {mean:.1f} cycles\n"
            f"median: {np.median(gaps):.0f}\nCV: {cv:.2f}\n"
            f"KS vs exp: {ks:.2f}\ntop-2 share: {top2_share:.0%}\n"
            f"> {xmax} cycles: {beyond:.1%}",
            transform=ax.transAxes, ha="right", va="top",
            bbox=dict(boxstyle="round", fc="white", alpha=0.8))
    fig.tight_layout()

    out = a.out or (a.csv.rsplit(".", 1)[0] +
                    f"_{a.cache.replace('$', '')}_{a.type}.png")
    fig.savefig(out, dpi=150)
    print(f"saved: {out}")


if __name__ == "__main__":
    main()
