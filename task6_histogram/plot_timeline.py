#!/usr/bin/env python3
"""
plot_timeline.py - show WHEN and WHERE each cache miss happened

x = SystemC time (ns = cycles @ 1 GHz), y = missed address.
Each program phase (pk boot, array init, MESS kernel, printf) shows up as its
own band/streak, so you can pick a time window for plot_intermiss.py --start/--end.

Usage:
  python3 plot_timeline.py mess_misses.csv --out mess_timeline.png
"""
import argparse
import csv

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

p = argparse.ArgumentParser()
p.add_argument("csv")
p.add_argument("--out", default="timeline.png")
a = p.parse_args()

series = {}   # (cache, type) -> ([times], [addresses])
with open(a.csv) as f:
    for row in csv.DictReader(f):
        key = (row["cache"], row["type"])
        t, addr = series.setdefault(key, ([], []))
        t.append(int(row["time_ns"]))
        addr.append(int(row["addr"], 16))

fig, ax = plt.subplots(figsize=(11, 5))
colors = {("D$", "R"): "tab:blue", ("D$", "W"): "tab:orange", ("I$", "R"): "tab:green"}
for key, (t, addr) in sorted(series.items()):
    ax.scatter(t, addr, s=1, color=colors.get(key, "gray"),
               label=f"{key[0]} {'read' if key[1] == 'R' else 'write'} ({len(t)})")
ax.set_xlabel("time (ns = cycles @ 1 GHz)")
ax.set_ylabel("missed address")
ax.set_title(f"Cache-miss timeline - {a.csv}")
ax.legend(markerscale=8)
fig.tight_layout()
fig.savefig(a.out, dpi=150)
print(f"saved: {a.out}")
