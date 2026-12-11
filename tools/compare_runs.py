#!/usr/bin/env python3
"""Compares replay recordings of the same script with each other, tick by tick: screen
frames run, the clock's step and the C library's rand() state as each tick started.

A replay that matches the original is not enough: the same script must also give the
same run every time. Runs that agree on these are taken as repeatable.

Usage: tools/compare_runs.py A.bin B.bin [C.bin ...]   (each later run against A)
Streams the recordings (tens of MB), as every reader of recordings must.
"""
import os, struct, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ig2rec

HOLDRAND = 0x71c160  # the C library's rand() state


def per_tick(path):
    rec = ig2rec.Recording(path)
    prev = None
    for i, t in enumerate(ig2rec.iter_ticks(rec)):
        ms = t.start['ms']
        step = ms - prev if prev is not None else 0
        prev = ms
        rand = None
        for off, b in (t.screen_writes or ()):
            a0 = rec.header.data_start + off
            if a0 <= HOLDRAND and HOLDRAND + 4 <= a0 + len(b):
                rand = struct.unpack_from('<I', b, HOLDRAND - a0)[0]
        yield i, t.start['frames'], step, rand


def main(paths):
    if len(paths) < 2:
        sys.exit(__doc__)
    streams = [per_tick(p) for p in paths]
    counts = [{'frames': 0, 'clock': 0, 'rand': 0, 'ticks': 0} for _ in paths[1:]]
    shown = [0] * len(paths[1:])
    for rows in zip(*streams):
        a = rows[0]
        for j, b in enumerate(rows[1:]):
            counts[j]['ticks'] += 1
            if a[0] < 3:  # the load's first ticks run before the replay steers
                continue
            for k, x, y in (('frames', a[1], b[1]), ('clock', a[2], b[2]), ('rand', a[3], b[3])):
                if x != y:
                    counts[j][k] += 1
                    if shown[j] < 5:
                        print("%s: tick %d %s %s vs %s" % (os.path.basename(paths[j + 1]), a[0], k, x, y))
                        shown[j] += 1
    same = True
    for j, c in enumerate(counts):
        print("%s vs %s: %d ticks; differing: frames %d, clock %d, rand %d" % (
            os.path.basename(paths[0]), os.path.basename(paths[j + 1]), c['ticks'],
            c['frames'], c['clock'], c['rand']))
        same = same and not (c['frames'] or c['clock'] or c['rand'])
    print("identical" if same else "NOT identical")
    return 0 if same else 1


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
