#!/usr/bin/env python3
"""Compare a played space battle between the original and the port, step by step.

    tools/battle_diff.py ORIGINAL.bin PORT.dump [--from STEP] [--to STEP] [--max N]

ORIGINAL.bin is a recording with HEAP_BATTLE* heap copies: IG2REC_BATTLE_FROM/_TO (the
battle record, its objects, fighter wings and shot lists at every tick start) or, since
2026-12-20, any recording of a space battle (IG2REC_BATTLE, on by default: the same at
each new battle step, the record only now and then); PORT.dump is
what setup_check writes with IG2_BATTLE_DUMP=FILE[:FROM:TO]. Both are lined up by the
battle's step count (+0xc4c), so the tick numbering does not matter. For the first step
whose objects or shots differ it lists the differing words (object index or shot type
and index, byte offset, both values as hex and float). Words where the port holds an
address in its heap arena (0x20000000..0x2fffffff) and the original another value are
pointers and are skipped, as are the battle record's (screen state, not compared).
Words that already differ at the first step compared (the scene's set-up, which the port
does not make) are the baseline: only words that differ later are reported, unless
--baseline-too.
--battles compares every battle of the recording (the Nth against the port's Nth; a step count
that goes back starts the next battle) and prints one line each: the steps compared, the first
step with a real difference and the words that differ most. Floats less than 1e-4 of their
size (or 1e-4) apart are left out there, and the words of SCENE.
Streams both files; memory stays small (except without --battles, a long PORT.dump).
"""
import argparse
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ig2rec as R  # noqa: E402

KIND_RECORD, KIND_OBJECTS, KIND_SHOTS, KIND_WINGS = 7, 8, 9, 10

# bits of words nothing in the simulation reads: (kind, byte offset in the entry) -> mask
# of the bits to leave out
IGNORE = {
    ('shot', 0x38): 0xffffffff,  # the position's fourth word (copied as 16 bytes)
    ('shot', 0x58): 0xffffffff,  # the direction's fourth word (copied as 16 bytes)
    # Shot_UpdateSound's (0x57cb90) own state: the sound pending flag (+0x67, a byte in
    # the +0x64 word), the channels (+0x74..+0x7c) and its volume counters (+0x80, +0x84); the port plays
    # no sound
    ('shot', 0x64): 0xff000000, ('shot', 0x74): 0xffffffff, ('shot', 0x78): 0xffffffff,
    # read only by SpaceBattle_DrawCombatEffects (0x56e420): the screen's
    ('obj', 0x188): 0xffffffff, ('obj', 0x18c): 0xffffffff,
    ('shot', 0x7c): 0xffffffff, ('shot', 0x80): 0xffffffff, ('shot', 0x84): 0xffffffff,
}


def original_steps(path, lo, hi, again=False):
    """Yields (step, {('obj', 0) | ('shot', type): bytes}) per tick start, first one per step
    (again: a later battle's same step counts too)."""
    cur, step, seen = {}, None, set()
    for rt, _off, p in R.iter_records(path):
        if rt == R.REC_TICK:
            if step is not None and step not in seen and lo <= step <= hi:
                seen = {step} if again else seen | {step}
                yield step, cur
            cur, step = {}, None
        elif rt == R.REC_HEAP_COPY:
            kind, owner, index, _h = struct.unpack_from('<HHII', p)
            if kind == KIND_OBJECTS:
                cur[('obj', 0)] = p[12:]
                step = index
            elif kind == KIND_WINGS:
                cur[('wing', 0)] = p[12:]
                step = index
            elif kind == KIND_SHOTS:
                cur[('shot', owner)] = p[12:]
                step = index
    if step is not None and step not in seen and lo <= step <= hi:
        yield step, cur


def port_steps(path, lo, hi, again=False):
    cur, step, seen = {}, None, set()
    with open(path, 'rb') as f:
        while True:
            head = f.read(20)
            if len(head) < 20:
                break
            _tick, kind, owner, st, n = struct.unpack('<5I', head)
            b = f.read(n)
            if kind == KIND_RECORD:
                if step is not None and step not in seen and lo <= step <= hi:
                    seen = {step} if again else seen | {step}
                    yield step, cur
                cur, step = {}, st
            elif kind == KIND_OBJECTS:
                cur[('obj', 0)] = b
            elif kind == KIND_WINGS:
                cur[('wing', 0)] = b
            elif kind == KIND_SHOTS:
                cur[('shot', owner)] = b
    if step is not None and step not in seen and lo <= step <= hi:
        yield step, cur


def differences(o, p, size, what, key, base):
    out = []
    for i in range(0, min(len(o), len(p)) - 3, 4):
        a, b = struct.unpack_from('<I', o, i)[0], struct.unpack_from('<I', p, i)[0]
        keep = ~IGNORE.get((key[0], i % size), 0) & 0xffffffff
        if (a ^ b) & keep == 0 or 0x20000000 <= b < 0x30000000 or (key, i) in base:
            continue
        fa, fb = struct.unpack_from('<f', o, i)[0], struct.unpack_from('<f', p, i)[0]
        out.append(((key, i), '%s %d +0x%x: original %08x (%g) port %08x (%g)' % (what, i // size, i % size, a, fa, b, fb)))
    if len(o) != len(p):
        out.append(((key, -1), '%s: original %d entries, port %d' % (what, len(o) // size, len(p) // size)))
    return out


def all_steps(gen):
    """The generator's steps with the battle's number: (battle, step, copies)."""
    battle, last = 0, None
    for step, cur in gen:
        if last is not None and step < last:
            battle += 1
        last = step
        yield battle, step, cur


def close(text):
    """Whether a differences() line's two floats are the same but for the last bits."""
    try:
        a, b = (float(x.split('(')[1].rstrip(')')) for x in text.split('original ')[1].split(' port '))
    except (IndexError, ValueError):
        return False
    tiny = 1e-30  # an integer looks like a denormal: compared exactly
    return (abs(a) > tiny or a == 0) and (abs(b) > tiny or b == 0) and abs(a - b) <= 1e-4 * max(1.0, abs(a))


# words of an object --battles leaves out: the scene's pointers, which the port keeps at 0
# (+0x34..+0x40, +0x180, +0x184), and +0x12c, a stack word the original never sets
SCENE = {0x34, 0x38, 0x3c, 0x40, 0x12c, 0x180, 0x184}


def compare_battles(args):
    import collections
    port = all_steps(port_steps(args.port, args.lo, args.hi, True))
    have = next(port, None)
    stats = {}
    for battle, step, orig in all_steps(original_steps(args.original, args.lo, args.hi, True)):
        while have is not None and have[:2] < (battle, step):
            have = next(port, None)
        s = stats.setdefault(battle, {'n': 0, 'last': 0, 'base': set(), 'first': None, 'words': collections.Counter()})
        s['last'] = step
        if have is None or have[:2] != (battle, step):
            continue
        s['n'] += 1
        diffs = []
        for key in sorted(set(orig) | set(have[2])):
            size = 600 if key[0] == 'obj' else 0xa8
            diffs += differences(orig.get(key, b''), have[2].get(key, b''), size, key[0], key, s['base'])
        if s['n'] == 1:
            s['base'] = {k for k, _ in diffs if k[1] >= 0}
            continue
        diffs = [(k, t) for k, t in diffs if not close(t) and not (k[0][0] == 'obj' and k[1] >= 0 and k[1] % 600 in SCENE)]
        for (key, i), _t in diffs:
            s['words'][(key[0], hex(i % (600 if key[0] == 'obj' else 0xa8)) if i >= 0 else 'count')] += 1
        if diffs and s['first'] is None:
            s['first'] = (step, len(diffs), diffs[0][1])
    for battle, s in sorted(stats.items()):
        print('battle %d: %d steps compared, to step %d; first difference %s' % (battle + 1, s['n'], s['last'], s['first']))
        if s['words']:
            print('   ' + ', '.join('%s +%s x%d' % (k, w, c) for (k, w), c in s['words'].most_common(12)))
    return 0


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('original')
    ap.add_argument('port')
    ap.add_argument('--from', dest='lo', type=int, default=0)
    ap.add_argument('--to', dest='hi', type=int, default=1 << 30)
    ap.add_argument('--max', type=int, default=30, help='differing words to list (default 30)')
    ap.add_argument('--all', action='store_true', help='list every differing step, not only the first')
    ap.add_argument('--baseline-too', action='store_true', help="report the first step's differences as well")
    ap.add_argument('--battles', action='store_true', help='one line for every battle of the recording')
    args = ap.parse_args()
    if args.battles:
        return compare_battles(args)
    ports = dict(port_steps(args.port, args.lo, args.hi))
    compared = 0
    base = set()
    for step, orig in original_steps(args.original, args.lo, args.hi):
        port = ports.get(step)
        if port is None:
            continue
        compared += 1
        diffs = []
        for key in sorted(set(orig) | set(port)):
            o, p = orig.get(key, b''), port.get(key, b'')
            if key[0] == 'obj':
                diffs += differences(o, p, 600, 'object', key, base)
            elif key[0] == 'wing':
                diffs += differences(o, p, 0xa8, 'wing', key, base)
            else:
                diffs += differences(o, p, 0xa8, 'shot type %d' % key[1], key, base)
        if compared == 1 and not args.baseline_too:
            base = {k for k, _ in diffs if k[1] >= 0}
            print('step %d: %d words differ from the start (baseline, not reported)' % (step, len(base)))
            continue
        diffs = [t for _, t in diffs]
        if diffs:
            print('step %d: %d differing words' % (step, len(diffs)))
            for d in diffs[:args.max]:
                print('  ' + d)
            if not args.all:
                return 1
    print('%d steps compared, no difference' % compared)
    return 0


if __name__ == '__main__':
    sys.exit(main())
