#!/usr/bin/env python3
"""imagediff.py PORT.data SNAPSHOT.data [--base 694000] [--names names.csv] [--top N] [--skip A-B ...]

Compares the port's .data image with a recording snapshot and lists the differing
bytes grouped by the ig2source symbol at or below each address (names.csv), largest
groups first. Used to see which globals a step of the port has not set yet."""
import argparse, bisect, csv, os, re

ap = argparse.ArgumentParser()
ap.add_argument("port")
ap.add_argument("snap")
ap.add_argument("--base", default="694000")
ap.add_argument("--names", default=os.path.expanduser("~/repositories/ig2source/names/names.csv"))
ap.add_argument("--top", type=int, default=60)
ap.add_argument("--skip", nargs="*", default=[], help="address ranges A-B (hex) to leave out")
args = ap.parse_args()
base = int(args.base, 16)
a, b = open(args.port, "rb").read(), open(args.snap, "rb").read()
syms = []
with open(args.names, newline="", encoding="utf-8") as f:
    for r in csv.DictReader(f):
        m = re.search(r"_([0-9a-f]{8})$", r["symbol"])
        if m and r["kind"] in ("data", "label"):
            syms.append((int(m.group(1), 16), r["name"]))
syms.sort()
addrs = [s[0] for s in syms]
skips = [tuple(int(x, 16) for x in r.split("-")) for r in args.skip]
groups = {}
for i in range(min(len(a), len(b))):
    if a[i] != b[i]:
        addr = base + i
        if any(lo <= addr < hi for lo, hi in skips):
            continue
        k = bisect.bisect_right(addrs, addr) - 1
        key = syms[k] if k >= 0 else (0, "?")
        g = groups.setdefault(key, [0, addr, addr])
        g[0] += 1
        g[2] = addr
total = sum(g[0] for g in groups.values())
print("%d bytes differ in %d symbols" % (total, len(groups)))
for (sa, name), (n, lo, hi) in sorted(groups.items(), key=lambda kv: -kv[1][0])[: args.top]:
    print("%7d  %08x %-48s %08x-%08x" % (n, sa, name, lo, hi))
