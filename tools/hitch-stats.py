#!/usr/bin/env python3
"""Frame-time summary of a hitch.txt (sdmc:/aw360/hitch-only.txt run).

Every hitch block holds the exact time of one slow frame (60 ms+) and a histogram of the
frames since the previous hitch, so the whole run's distribution is known (to the bucket).
"""
import re, sys

BUCKETS = [(0, 25), (25, 40), (40, 55), (55, 70), (70, 100), (100, None)]
NAMES = ["<25 ms", "25-40", "40-55", "55-70", "70-100", "100+"]

hist = [0] * 6
hitches = []      # (seconds since start, ms)
last_s = 0.0
for line in open(sys.argv[1], encoding="utf-8", errors="replace"):
    m = re.match(r"== ([\d.]+) s, .* took (\d+) ms", line)
    if m:
        last_s = float(m.group(1)); hitches.append((last_s, int(m.group(2))))
        continue
    m = re.match(r"frames since the last hitch: <25 ms (\d+), <40 (\d+), <55 (\d+), <70 (\d+), <100 (\d+), more (\d+)", line)
    if m:
        for i, v in enumerate(m.groups()): hist[i] += int(v)

total = sum(hist)
if not total:
    sys.exit("no frame histogram in this file")
minutes = last_s / 60
print(f"run: {minutes:.1f} min, {total} frames")
for name, n in zip(NAMES, hist):
    print(f"  {name:>7}: {n:7d}  {100 * n / total:6.2f} %")

def worst(frac):
    """Upper bound of the frame time below which (1 - frac) of the frames are."""
    k = total * frac          # frames in the worst tail
    acc = 0
    for (lo, hi), n in zip(reversed(BUCKETS), reversed(hist)):
        acc += n
        if acc >= k:
            return f"{lo}-{hi} ms" if hi else f"{lo}+ ms"
    return "-"

big = sorted(ms for _, ms in hitches)
print(f"worst 1% of frames:   {worst(0.01)}")
print(f"worst 0.1% of frames: {worst(0.001)}")
print(f"max: {big[-1] if big else 0} ms")
for lim in (100, 200, 500):
    n = sum(1 for ms in big if ms >= lim)
    print(f"freezes of {lim} ms+: {n} ({n / minutes:.1f} per minute)" if minutes else "")
print("longest:", ", ".join(f"{ms} ms at {int(s // 60)}:{int(s % 60):02d}" for s, ms in sorted(hitches, key=lambda h: -h[1])[:8]))
